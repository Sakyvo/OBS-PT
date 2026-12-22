#include "obspt-bootstrap.h"
#include "obspt-bootstrap-model.h"
#include "obspt-record-path-policy.hpp"
#include "obs-app.hpp"
#include "platform.hpp"

#include <obs.h>
#include <util/base.h>
#include <util/dstr.h>
#include <util/platform.h>
#include <util/config-file.h>

#include <obs-data.h>

#include <QApplication>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QMessageBox>
#include <QPushButton>
#include <QScreen>
#include <QString>
#include <QUrl>

#include <ctime>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>
#include <sys/types.h>

#ifdef _WIN32
#include <windows.h>
#include <objbase.h>
#endif

static bool path_under_system_protected_dir(const char *path)
{
#ifdef _WIN32
	if (!path)
		return false;

	wchar_t prog_files[MAX_PATH] = {0};
	wchar_t prog_files_x86[MAX_PATH] = {0};
	wchar_t windir[MAX_PATH] = {0};

	DWORD pf = GetEnvironmentVariableW(L"ProgramFiles", prog_files,
					   MAX_PATH);
	DWORD pf86 = GetEnvironmentVariableW(L"ProgramFiles(x86)",
					     prog_files_x86, MAX_PATH);
	UINT wd = GetWindowsDirectoryW(windir, MAX_PATH);

	wchar_t w_path[1024] = {0};
	if (os_utf8_to_wcs(path, 0, w_path, sizeof(w_path) / sizeof(wchar_t)) ==
	    0)
		return false;

	auto starts_with = [&](const wchar_t *prefix, size_t prefix_len) {
		if (prefix_len == 0)
			return false;
		size_t plen = wcslen(w_path);
		if (plen < prefix_len)
			return false;
		return _wcsnicmp(w_path, prefix, prefix_len) == 0;
	};

	if (pf > 0 && starts_with(prog_files, pf))
		return true;
	if (pf86 > 0 && starts_with(prog_files_x86, pf86))
		return true;
	if (wd > 0 && starts_with(windir, wd))
		return true;
	return false;
#else
	(void)path;
	return false;
#endif
}

write_probe_result_t probe_install_root_writable(const char *install_root)
{
#ifdef _WIN32
	if (!install_root || !*install_root)
		return WRITE_PROBE_UNKNOWN;

	GUID guid;
	if (CoCreateGuid(&guid) != S_OK)
		return WRITE_PROBE_UNKNOWN;

	wchar_t guid_str[64] = {0};
	StringFromGUID2(guid, guid_str, 64);

	struct dstr probe_path;
	dstr_init(&probe_path);
	dstr_copy(&probe_path, install_root);
	dstr_replace(&probe_path, "\\", "/");
	if (probe_path.len > 0 &&
	    probe_path.array[probe_path.len - 1] != '/')
		dstr_cat_ch(&probe_path, '/');
	dstr_cat(&probe_path, ".write_probe_");

	char guid_mbs[64] = {0};
	os_wcs_to_utf8(guid_str, 0, guid_mbs, sizeof(guid_mbs));
	for (char *p = guid_mbs; *p; ++p) {
		if (*p == '{' || *p == '}')
			*p = '_';
	}
	dstr_cat(&probe_path, guid_mbs);
	dstr_cat(&probe_path, ".tmp");

	wchar_t w_path[1024] = {0};
	os_utf8_to_wcs(probe_path.array, 0, w_path,
		       sizeof(w_path) / sizeof(wchar_t));

	HANDLE h = CreateFileW(w_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
			       FILE_ATTRIBUTE_TEMPORARY, NULL);
	DWORD err = (h == INVALID_HANDLE_VALUE) ? GetLastError() : 0;

	if (h != INVALID_HANDLE_VALUE) {
		CloseHandle(h);
		DeleteFileW(w_path);
		dstr_free(&probe_path);
		return WRITE_PROBE_OK;
	}

	dstr_free(&probe_path);

	switch (err) {
	case ERROR_ACCESS_DENIED:
		return path_under_system_protected_dir(install_root)
			       ? WRITE_PROBE_SYSTEM_PROTECTED
			       : WRITE_PROBE_UNKNOWN;
	case ERROR_WRITE_PROTECT:
		return WRITE_PROBE_READ_ONLY_VOLUME;
	case ERROR_VIRUS_INFECTED:
	case ERROR_VIRUS_DELETED:
		return WRITE_PROBE_ANTIVIRUS_BLOCKED;
	default:
		return WRITE_PROBE_UNKNOWN;
	}
#else
	(void)install_root;
	return WRITE_PROBE_OK;
#endif
}

void ShowWritePermissionFailureDialog(write_probe_result_t reason)
{
	(void)reason;
	QMessageBox::critical(nullptr,
			      QTStr("OBSPT.WriteProbeFailure.Title"),
			      QTStr("OBSPT.WriteProbeFailure.Body"),
			      QMessageBox::Ok);
}

static const char *POTPVP_PROFILE = "PotPvP";

static bool g_late_bootstrap_needed = false;
static bool g_show_first_run_dialog = false;
static bool g_bootstrap_version_pending = false;
/* Issue 059: the monitor-video repair (resolution write-back) is part of the
 * v3 semantics only. v4 repairs encoders exclusively, so the video repair is
 * gated on coming from a tree older than v3. */
static int g_bootstrap_version_prev = 0;
/* Issue 075 (ADR 0009): the installer records whether this tree came from an
 * older product version; the application performs the replacement once. */
static bool g_installer_migration_needed = false;
static bool g_video_color_migration_needed = false;

/* Issue 075: replace the user's dock layout with the packaged default.
 *
 * Only [BasicWindow] DockState is replaced - `geometry` holds the user's own
 * window size and stays theirs, and the window position is forced to centre
 * on every launch anyway. A missing packaged default is logged and skipped
 * rather than fatal, the same posture as on_resetUI_triggered(). */
static void apply_packaged_default_layout(config_t *global_config)
{
	if (!global_config)
		return;

	std::string defaultsIni;
	if (!GetDataFilePath("obspt-defaults/obs-studio/global.ini",
			     defaultsIni)) {
		blog(LOG_WARNING,
		     "[OBS-PT] packaged default layout unavailable "
		     "(install tree missing obspt-defaults); dock layout left "
		     "unchanged");
		return;
	}

	config_t *defaults = nullptr;
	if (config_open(&defaults, defaultsIni.c_str(), CONFIG_OPEN_EXISTING) !=
	    CONFIG_SUCCESS) {
		blog(LOG_WARNING,
		     "[OBS-PT] packaged default layout unreadable: %s",
		     defaultsIni.c_str());
		return;
	}

	const char *dockState =
		config_get_string(defaults, "BasicWindow", "DockState");
	if (dockState && *dockState)
		config_set_string(global_config, "BasicWindow", "DockState",
				  dockState);
	else
		blog(LOG_WARNING, "[OBS-PT] packaged default layout carries no "
				  "DockState; dock layout left unchanged");

	config_close(defaults);
}

static bool is_dir(const char *path)
{
	os_dir_t *dir = os_opendir(path);
	if (!dir)
		return false;
	os_closedir(dir);
	return true;
}

static void copy_path(char *dst, size_t size, const char *path)
{
	if (!dst || size == 0)
		return;
	snprintf(dst, size, "%s", path ? path : "");
}

static bool validate_ini_file(const char *rel_path, char *failed_path,
			      size_t failed_path_size)
{
	char abs_path[512];
	get_portable_path(abs_path, sizeof(abs_path), rel_path);

	if (!os_file_exists(abs_path)) {
		copy_path(failed_path, failed_path_size, abs_path);
		return false;
	}

	config_t *cfg = nullptr;
	if (config_open(&cfg, abs_path, CONFIG_OPEN_EXISTING) !=
	    CONFIG_SUCCESS) {
		copy_path(failed_path, failed_path_size, abs_path);
		return false;
	}

	config_close(cfg);
	return true;
}

static bool validate_json_file(const char *rel_path, char *failed_path,
			       size_t failed_path_size)
{
	char abs_path[512];
	get_portable_path(abs_path, sizeof(abs_path), rel_path);

	if (!os_file_exists(abs_path)) {
		copy_path(failed_path, failed_path_size, abs_path);
		return false;
	}

	obs_data_t *data = obs_data_create_from_json_file(abs_path);
	if (!data) {
		copy_path(failed_path, failed_path_size, abs_path);
		return false;
	}

	obs_data_release(data);
	return true;
}

static bool validate_preset_files(char *failed_path,
				  size_t failed_path_size)
{
	if (!validate_ini_file("obs-studio/global.ini", failed_path,
			       failed_path_size))
		return false;
	if (!validate_ini_file(
		    "obs-studio/basic/profiles/PotPvP/basic.ini", failed_path,
		    failed_path_size))
		return false;
	if (!validate_json_file(
		    "obs-studio/basic/profiles/PotPvP/recordEncoder.json",
		    failed_path, failed_path_size))
		return false;
	if (!validate_json_file(
		    "obs-studio/basic/profiles/PotPvP/streamEncoder.json",
		    failed_path, failed_path_size))
		return false;
	if (!validate_json_file(
		    "obs-studio/basic/profiles/PotPvP/service.json",
		    failed_path, failed_path_size))
		return false;
	if (!validate_json_file("obs-studio/basic/scenes/PotPvP.json",
				failed_path, failed_path_size))
		return false;

	return true;
}

bool validate_obspt_preset_files(char *failed_path,
				    size_t failed_path_size)
{
	return validate_preset_files(failed_path, failed_path_size);
}

void ShowPresetIntegrityFailureDialog(const char *failed_path)
{
	QString body = QTStr("OBSPT.PresetFailure.Body")
			       .arg(QString::fromUtf8(failed_path ? failed_path
								   : ""));

	QMessageBox mb(QMessageBox::Critical,
		       QTStr("OBSPT.PresetFailure.Title"), body,
		       QMessageBox::NoButton, nullptr);
	QPushButton *openButton = mb.addButton(
		QTStr("OBSPT.PresetFailure.OpenInstallRoot"),
		QMessageBox::ActionRole);
	QPushButton *exitButton = mb.addButton(
		QTStr("OBSPT.PresetFailure.Exit"),
		QMessageBox::RejectRole);
	mb.setDefaultButton(exitButton);

	mb.exec();

	if (mb.clickedButton() == openButton) {
		char install_root[512];
		get_portable_path(install_root, sizeof(install_root), "");
		QDesktopServices::openUrl(
			QUrl::fromLocalFile(QString::fromUtf8(install_root)));
	}
}

void prepare_obspt_global_config(config_t *global_config)
{
	if (!global_config)
		return;

	bool config_changed = false;
	int updater_settings_version = (int)config_get_int(
		global_config, "OBSPTUpdater", "SettingsVersion");
	if (updater_settings_version < 1) {
		config_set_bool(global_config, "General", "EnableAutoUpdates", true);
		config_set_int(global_config, "OBSPTUpdater", "SettingsVersion", 1);
		config_changed = true;
	}

	bool first_run_completed =
		config_get_bool(global_config, "OBSPT", "FirstRunCompleted");
	int bootstrap_version =
		(int)config_get_int(global_config, "OBSPT", "BootstrapVersion");
	bool needs_repair =
		!first_run_completed ||
		bootstrap_version < OBSPT_BOOTSTRAP_VERSION;

	/* Issue 075: a missing marker reads as 0, so a tree the installer
	 * never touched still migrates exactly once. */
	int installer_migration_version = (int)config_get_int(
		global_config, "OBSPT", "InstallerMigrationVersion");
	g_installer_migration_needed = obspt_installer_migration_needed(
		installer_migration_version);
	int video_color_migration_version = (int)config_get_int(
		global_config, "OBSPT", "VideoColorMigrationVersion");
	g_video_color_migration_needed = obspt_video_color_migration_needed(
		video_color_migration_version);

	g_late_bootstrap_needed = needs_repair;
	g_show_first_run_dialog = !first_run_completed;
	g_bootstrap_version_pending = needs_repair;
	g_bootstrap_version_prev = bootstrap_version;

	if (needs_repair) {
		config_set_string(global_config, "Basic", "Profile",
				  POTPVP_PROFILE);
		config_set_string(global_config, "Basic", "ProfileDir",
				  POTPVP_PROFILE);
		config_set_string(global_config, "Basic", "SceneCollection",
				  POTPVP_PROFILE);
		config_set_string(global_config, "Basic",
				  "SceneCollectionFile", POTPVP_PROFILE);
	}

	if (needs_repair && config_has_user_value(global_config, "General",
						 "Language")) {
		const char *lang = config_get_string(global_config, "General",
						     "Language");
		if (lang && strcmp(lang, "en-US") == 0)
			config_remove_value(global_config, "General",
					    "Language");
		config_changed = true;
	}

	if (needs_repair) {
		config_set_bool(global_config, "General", "FirstRun", true);
		config_set_int(global_config, "General", "LastVersion",
			       LIBOBS_API_VER);
		config_changed = true;
	}

	if (config_changed)
		config_save_safe(global_config, "tmp", nullptr);
}

static void apply_monitor_video_to_profile(const char *profile_name)
{
	QScreen *screen = QGuiApplication::primaryScreen();
	if (!screen)
		return;

	qreal dpr = screen->devicePixelRatio();
	uint32_t cx = (uint32_t)(screen->size().width() * dpr);
	uint32_t cy = (uint32_t)(screen->size().height() * dpr);
	if (cx < 8 || cy < 8)
		return;

	char rel_path[512];
	snprintf(rel_path, sizeof(rel_path),
		 "obs-studio/basic/profiles/%s/basic.ini", profile_name);
	char ini_path[512];
	get_portable_path(ini_path, sizeof(ini_path), rel_path);

	config_t *cfg = nullptr;
	if (config_open(&cfg, ini_path, CONFIG_OPEN_EXISTING) !=
	    CONFIG_SUCCESS) {
		blog(LOG_WARNING, "[OBS-PT] basic.ini not found: %s",
		     ini_path);
		return;
	}

	config_set_uint(cfg, "Video", "BaseCX", cx);
	config_set_uint(cfg, "Video", "BaseCY", cy);
	config_set_uint(cfg, "Video", "OutputCX", cx);
	config_set_uint(cfg, "Video", "OutputCY", cy);
	config_set_uint(cfg, "Video", "FPSType", 0);
	config_set_string(cfg, "Video", "FPSCommon", "480");
	config_set_uint(cfg, "Video", "FPSInt", 480);
	config_set_uint(cfg, "Video", "FPSNum", 480);
	config_set_uint(cfg, "Video", "FPSDen", 1);
	config_save_safe(cfg, "tmp", nullptr);
	config_close(cfg);

	blog(LOG_INFO,
	     "[OBS-PT] applied monitor video to %s: %ux%u @480fps",
	     profile_name, cx, cy);
}

bool run_obspt_early_bootstrap(config_t *global_config)
{
	char failed_path[512] = {0};

	if (!validate_preset_files(failed_path, sizeof(failed_path))) {
		ShowPresetIntegrityFailureDialog(failed_path);
		return false;
	}

	char recordings_path[512];
	get_portable_path(recordings_path, sizeof(recordings_path),
			  "recordings");
	if (os_mkdirs(recordings_path) == MKDIR_ERROR &&
	    !is_dir(recordings_path)) {
		ShowPresetIntegrityFailureDialog(recordings_path);
		return false;
	}

	if (g_late_bootstrap_needed &&
	    obspt_bootstrap_needs_video_repair(g_bootstrap_version_prev))
		apply_monitor_video_to_profile(POTPVP_PROFILE);

	if (global_config && g_bootstrap_version_pending) {
		config_set_int(global_config, "OBSPT", "BootstrapVersion",
			       OBSPT_BOOTSTRAP_VERSION);
		if (config_save_safe(global_config, "tmp", nullptr) ==
		    CONFIG_SUCCESS)
			g_bootstrap_version_pending = false;
	}

	return true;
}

static bool encoder_registered(const char *id)
{
	const char *val = nullptr;
	for (size_t i = 0; obs_enum_encoder_types(i, &val); ++i) {
		if (val && strcmp(val, id) == 0)
			return true;
	}
	return false;
}

static const char *kEncoderPriority[] = {
	"jim_nvenc", "h264_texture_amf", "obs_qsv11",
	"ffmpeg_nvenc", "obs_x264", nullptr,
};

/* Issue 066: recording prefers a hardware HEVC encoder; streaming keeps the
 * H.264 probe above (HEVC streaming is a separate, codec-flagged path). */
encoder_probe_result_t probe_record_encoder(void)
{
	encoder_probe_result_t r{};
	for (int i = 0;; ++i) {
		const char *id = obspt_recording_hevc_preference(i);
		if (!id)
			break;
		if (encoder_registered(id)) {
			r.encoder_id = id;
			r.is_software_fallback = false;
			return r;
		}
	}
	return probe_h264_record_encoder();
}

/* The H.264 probe. Recording falls back to it when no hardware HEVC encoder
 * is registered; streaming uses it directly. */
encoder_probe_result_t probe_h264_record_encoder(void)
{
	encoder_probe_result_t r{};
	for (int i = 0; kEncoderPriority[i]; ++i) {
		if (encoder_registered(kEncoderPriority[i])) {
			r.encoder_id = kEncoderPriority[i];
			r.is_software_fallback =
				strcmp(kEncoderPriority[i], "obs_x264") == 0;
			return r;
		}
	}
	r.encoder_id = "obs_x264";
	r.is_software_fallback = true;
	return r;
}

static int64_t default_get_current_time_sec(void)
{
	return (int64_t)time(NULL);
}

static int default_list_files(const char *dir, const char *glob_pat,
			      char ***out, size_t *count)
{
	*out = NULL;
	*count = 0;
	if (!dir || !glob_pat)
		return -1;

	struct dstr pattern;
	dstr_init(&pattern);
	dstr_copy(&pattern, dir);
	if (pattern.len > 0 &&
	    pattern.array[pattern.len - 1] != '/' &&
	    pattern.array[pattern.len - 1] != '\\')
		dstr_cat_ch(&pattern, '/');
	dstr_cat(&pattern, glob_pat);

	os_glob_t *g = NULL;
	int ret = os_glob(pattern.array, 0, &g);
	dstr_free(&pattern);
	if (ret != 0 || !g)
		return 0;

	if (g->gl_pathc == 0) {
		os_globfree(g);
		return 0;
	}

	char **arr = (char **)bzalloc(sizeof(char *) * g->gl_pathc);
	size_t n = 0;
	for (size_t i = 0; i < g->gl_pathc; ++i) {
		if (g->gl_pathv[i].directory)
			continue;
		arr[n++] = bstrdup(g->gl_pathv[i].path);
	}
	os_globfree(g);
	*out = arr;
	*count = n;
	return 0;
}

static int default_get_mtime_sec(const char *path, int64_t *out)
{
	struct stat st = {0};
	if (os_stat(path, &st) != 0)
		return -1;
	*out = (int64_t)st.st_mtime;
	return 0;
}

static int default_unlink_file(const char *path)
{
	return os_unlink(path);
}

int sweep_retention(const char *dir, int retention_days, const char *glob_pat,
		    const sweep_deps_t *deps)
{
	if (!dir || retention_days <= 0 || !glob_pat)
		return 0;

	sweep_deps_t d;
	if (deps) {
		d = *deps;
	} else {
		d.get_current_time_sec = default_get_current_time_sec;
		d.list_files = default_list_files;
		d.get_mtime_sec = default_get_mtime_sec;
		d.unlink_file = default_unlink_file;
	}

	if (!os_file_exists(dir))
		return 0;

	char **files = NULL;
	size_t count = 0;
	if (d.list_files(dir, glob_pat, &files, &count) != 0 || count == 0) {
		if (files) {
			for (size_t i = 0; i < count; ++i)
				bfree(files[i]);
			bfree(files);
		}
		return 0;
	}

	const int64_t now = d.get_current_time_sec();
	const int64_t threshold = (int64_t)retention_days * 86400;
	int deleted = 0;

	for (size_t i = 0; i < count; ++i) {
		int64_t mtime = 0;
		if (d.get_mtime_sec(files[i], &mtime) != 0) {
			bfree(files[i]);
			continue;
		}
		if (now - mtime > threshold) {
			if (d.unlink_file(files[i]) == 0) {
				++deleted;
			} else {
				blog(LOG_WARNING,
				     "sweep_retention: failed to unlink %s",
				     files[i]);
			}
		}
		bfree(files[i]);
	}
	bfree(files);
	return deleted;
}

bool is_first_run(void)
{
	char path[512];
	get_portable_path(path, sizeof(path), "obs-studio/global.ini");
	config_t *cfg = nullptr;
	if (config_open(&cfg, path, CONFIG_OPEN_EXISTING) != CONFIG_SUCCESS)
		return true;
	bool completed =
		config_get_bool(cfg, "OBSPT", "FirstRunCompleted");
	config_close(cfg);
	return !completed;
}

void apply_record_path_to_config(config_t *cfg, const char *abs_path)
{
	if (!cfg || !abs_path || !*abs_path)
		return;

	/* Recording directories are user-owned. An overwrite install restores
	 * the old active Profile's values before this runs, so only initialise
	 * the slots that were never set - each judged on its own. */
	const OBSPTRecordPathPlan plan = OBSPTPlanRecordPaths(
		config_get_string(cfg, "SimpleOutput", "FilePath"),
		config_get_string(cfg, "AdvOut", "RecFilePath"),
		config_get_string(cfg, "AdvOut", "FFFilePath"));

	if (plan.writeSimpleOutput)
		config_set_string(cfg, "SimpleOutput", "FilePath", abs_path);
	if (plan.writeAdvancedRecording)
		config_set_string(cfg, "AdvOut", "RecFilePath", abs_path);
	if (plan.writeCustomFFmpeg)
		config_set_string(cfg, "AdvOut", "FFFilePath", abs_path);
}

static int recording_quality_value(const char *encoder_id, int base_cy)
{
	const bool below_1080 = base_cy > 0 && base_cy < 1080;
	if (strcmp(encoder_id, "h264_texture_amf") == 0)
		return below_1080 ? 22 : 27;

	return below_1080 ? 20 : 27;
}

int apply_encoder_to_profile(const char *profile_name, const char *encoder_id,
			     int cqp)
{
	char rel_path[512];
	snprintf(rel_path, sizeof(rel_path),
		 "obs-studio/basic/profiles/%s/recordEncoder.json",
		 profile_name);
	char abs_path[512];
	get_portable_path(abs_path, sizeof(abs_path), rel_path);

	obs_data_t *root = obs_data_create();
	obs_data_set_string(root, "encoder", encoder_id);

	if (strcmp(encoder_id, "obs_qsv11") == 0) {
		obs_data_set_string(root, "rate_control", "CQP");
		obs_data_set_int(root, "qpi", cqp);
		obs_data_set_int(root, "qpp", cqp);
		obs_data_set_int(root, "qpb", cqp);
		obs_data_set_string(root, "target_usage", "quality");
		obs_data_set_string(root, "profile", "high");
		obs_data_set_int(root, "keyint_sec",
				  obspt_recording_keyint_sec());
		obs_data_set_int(root, "bframes", 3);
		obs_data_set_string(root, "latency", "normal");
	} else if (strcmp(encoder_id, "h264_texture_amf") == 0) {
		/* Issue 059: texture-amf (upstream 30.2) property schema.
		 * Replaces the legacy AMF.H264.* exact-key template. */
		obs_data_set_string(root, "rate_control", "CQP");
		obs_data_set_int(root, "cqp", cqp);
		obs_data_set_int(root, "keyint_sec",
				  obspt_recording_keyint_sec());
		obs_data_set_string(root, "preset", "speed");
		obs_data_set_string(root, "profile", "high");
		obs_data_set_int(root, "bf", 0);
	} else if (strcmp(encoder_id, "obs_x264") == 0) {
		obs_data_set_string(root, "rate_control", "CRF");
		obs_data_set_int(root, "crf", cqp);
		obs_data_set_string(root, "preset", "veryfast");
		obs_data_set_string(root, "profile", "high");
		obs_data_set_string(root, "tune", "");
		obs_data_set_int(root, "keyint_sec",
				  obspt_recording_keyint_sec());
		obs_data_set_string(root, "x264opts", "");
	} else if (strcmp(encoder_id, "ffmpeg_nvenc") == 0) {
		obs_data_set_string(root, "rate_control", "CQP");
		obs_data_set_int(root, "cqp", cqp);
		obs_data_set_string(root, "preset2", "p1");
		obs_data_set_string(root, "tune", "hq");
		obs_data_set_string(root, "multipass", "disabled");
		obs_data_set_string(root, "profile", "high");
		obs_data_set_int(root, "bf", 0);
		obs_data_set_bool(root, "psycho_aq", false);
		obs_data_set_int(root, "keyint_sec",
				 obspt_recording_keyint_sec());
	} else if (strcmp(encoder_id, "jim_hevc_nvenc") == 0 ||
		   strcmp(encoder_id, "h265_texture_amf") == 0) {
		/* Issue 056/057: HEVC recording templates share the OBS-PT
		 * throughput philosophy (CQP, speed preset, no B-frames). */
		obs_data_set_string(root, "rate_control", "CQP");
		obs_data_set_int(root, "cqp", cqp);
		if (strcmp(encoder_id, "jim_hevc_nvenc") == 0) {
			obs_data_set_string(root, "preset2", "p1");
			obs_data_set_string(root, "tune", "hq");
			obs_data_set_string(root, "multipass", "disabled");
		} else {
			obs_data_set_string(root, "preset", "speed");
		}
		obs_data_set_string(root, "profile", "main");
		obs_data_set_int(root, "keyint_sec",
				  obspt_recording_keyint_sec());
		obs_data_set_int(root, "bf", 0);
	} else if (strcmp(encoder_id, "jim_av1_nvenc") == 0 ||
		   strcmp(encoder_id, "av1_texture_amf") == 0) {
		/* AV1 has no B-frames; QP scale differs per vendor and is
		 * handled inside each plugin's defaults. */
		obs_data_set_string(root, "rate_control", "CQP");
		obs_data_set_int(root, "cqp", cqp);
		if (strcmp(encoder_id, "jim_av1_nvenc") == 0) {
			obs_data_set_string(root, "preset2", "p1");
			obs_data_set_string(root, "tune", "hq");
			obs_data_set_string(root, "multipass", "disabled");
		} else {
			obs_data_set_string(root, "preset", "speed");
		}
		obs_data_set_string(root, "profile", "main");
		obs_data_set_int(root, "keyint_sec",
				  obspt_recording_keyint_sec());
	} else {
		/* jim_nvenc (default) */
		obs_data_set_string(root, "rate_control", "CQP");
		obs_data_set_int(root, "cqp", cqp);
		obs_data_set_string(root, "preset2", "p1");
		obs_data_set_string(root, "tune", "hq");
		obs_data_set_string(root, "multipass", "disabled");
		obs_data_set_string(root, "profile", "high");
		obs_data_set_int(root, "bf", 0);
		obs_data_set_bool(root, "psycho_aq", false);
	}

	bool ok = obs_data_save_json(root, abs_path);
	obs_data_release(root);
	if (!ok)
		blog(LOG_WARNING,
		     "[OBS-PT] failed to write recordEncoder.json: %s",
		     abs_path);
	return ok ? 0 : -1;
}

int apply_stream_encoder_to_profile(const char *profile_name)
{
	char rel_path[512];
	snprintf(rel_path, sizeof(rel_path),
		 "obs-studio/basic/profiles/%s/streamEncoder.json",
		 profile_name);
	char abs_path[512];
	get_portable_path(abs_path, sizeof(abs_path), rel_path);

	/* Issue 073: streaming is CBR at a fixed target so push bitrate is
	 * predictable. `rate_control` is understood by every streaming
	 * encoder OBS-PT ships (NVENC, texture-amf, x264). The streaming
	 * encoder id itself lives in [AdvOut] Encoder, not here. */
	obs_data_t *root = obs_data_create();
	obs_data_set_int(root, "bitrate", obspt_streaming_bitrate_kbps());
	obs_data_set_string(root, "rate_control", "CBR");
	obs_data_set_string(root, "profile", "high");

	bool ok = obs_data_save_json(root, abs_path);
	obs_data_release(root);
	if (!ok)
		blog(LOG_WARNING,
		     "[OBS-PT] failed to write streamEncoder.json: %s",
		     abs_path);
	return ok ? 0 : -1;
}

int apply_record_path_to_profile(const char *profile_name,
				  const char *abs_path)
{
	char rel_path[512];
	snprintf(rel_path, sizeof(rel_path),
		 "obs-studio/basic/profiles/%s/basic.ini", profile_name);
	char ini_path[512];
	get_portable_path(ini_path, sizeof(ini_path), rel_path);

	config_t *cfg = nullptr;
	if (config_open(&cfg, ini_path, CONFIG_OPEN_EXISTING) != CONFIG_SUCCESS) {
		blog(LOG_WARNING, "[OBS-PT] basic.ini not found: %s",
		     ini_path);
		return -1;
	}
	apply_record_path_to_config(cfg, abs_path);
	config_save_safe(cfg, "tmp", nullptr);
	config_close(cfg);
	return 0;
}

void mark_first_run_completed(void)
{
	config_t *global_config = qApp ? GetGlobalConfig() : nullptr;
	if (global_config) {
		config_set_bool(global_config, "OBSPT", "FirstRunCompleted",
				true);
		config_set_int(global_config, "OBSPT", "BootstrapVersion",
			       OBSPT_BOOTSTRAP_VERSION);
		config_save_safe(global_config, "tmp", nullptr);
		return;
	}

	char path[512];
	get_portable_path(path, sizeof(path), "obs-studio/global.ini");
	config_t *cfg = nullptr;
	if (config_open(&cfg, path, CONFIG_OPEN_ALWAYS) != CONFIG_SUCCESS)
		return;
	config_set_bool(cfg, "OBSPT", "FirstRunCompleted", true);
	config_set_int(cfg, "OBSPT", "BootstrapVersion",
		       OBSPT_BOOTSTRAP_VERSION);
	config_save_safe(cfg, "tmp", nullptr);
	config_close(cfg);
}

static bool migrate_video_colors(config_t *active_config)
{
	char profiles_path[512];
	if (GetConfigPath(profiles_path, sizeof(profiles_path),
			  "obs-studio/basic/profiles/*/basic.ini") <= 0)
		return false;

	os_glob_t *profiles = nullptr;
	if (os_glob(profiles_path, 0, &profiles) != 0 || !profiles)
		return false;

	bool migrated = profiles->gl_pathc > 0;
	const char *active_profile_dir = config_get_string(
		GetGlobalConfig(), "Basic", "ProfileDir");
	char active_suffix[512];
	snprintf(active_suffix, sizeof(active_suffix), "/%s/basic.ini",
		 active_profile_dir ? active_profile_dir : "");

	for (size_t i = 0; i < profiles->gl_pathc; ++i) {
		if (profiles->gl_pathv[i].directory)
			continue;
		config_t *profile = nullptr;
		if (config_open(&profile, profiles->gl_pathv[i].path,
				CONFIG_OPEN_EXISTING) != CONFIG_SUCCESS) {
			migrated = false;
			continue;
		}
		config_set_string(profile, "Video", "ColorSpace", "sRGB");
		config_set_string(profile, "Video", "ColorRange", "Full");
		if (config_save_safe(profile, "tmp", nullptr) != CONFIG_SUCCESS)
			migrated = false;

		size_t path_length = strlen(profiles->gl_pathv[i].path);
		size_t suffix_length = strlen(active_suffix);
		if (active_config && suffix_length <= path_length &&
		    strcmp(profiles->gl_pathv[i].path + path_length - suffix_length,
			   active_suffix) == 0) {
			config_set_string(active_config, "Video", "ColorSpace", "sRGB");
			config_set_string(active_config, "Video", "ColorRange", "Full");
			if (config_save_safe(active_config, "tmp", nullptr) !=
			    CONFIG_SUCCESS)
				migrated = false;
		}
		config_close(profile);
	}
	os_globfree(profiles);

	if (migrated) {
		config_t *global_config = GetGlobalConfig();
		config_set_int(global_config, "OBSPT", "VideoColorMigrationVersion",
			       OBSPT_VIDEO_COLOR_MIGRATION_VERSION);
		if (config_save_safe(global_config, "tmp", nullptr) ==
		    CONFIG_SUCCESS) {
			blog(LOG_INFO,
			     "[OBS-PT] migrated all profile video color defaults");
			return true;
		}
	}

	blog(LOG_WARNING,
	     "[OBS-PT] profile video color migration remains pending");
	return false;
}

bool run_first_run_bootstrap_if_needed(const char *active_profile_name,
				       config_t *active_config,
				       bool *out_is_software)
{
	bool first_run = is_first_run();
	if (g_video_color_migration_needed && !first_run &&
	    !g_late_bootstrap_needed && !g_installer_migration_needed) {
		g_video_color_migration_needed =
			!migrate_video_colors(active_config);
		if (out_is_software)
			*out_is_software = false;
		return false;
	}
	if (!first_run && !g_late_bootstrap_needed &&
	    !g_installer_migration_needed &&
	    !g_video_color_migration_needed) {
		if (out_is_software)
			*out_is_software = false;
		return false;
	}

	if (!active_profile_name || !*active_profile_name)
		active_profile_name = POTPVP_PROFILE;

	encoder_probe_result_t enc = probe_record_encoder();
	int base_cy = active_config
			      ? (int)config_get_uint(active_config, "Video",
						     "BaseCY")
			      : 0;
	int cqp = recording_quality_value(enc.encoder_id, base_cy);
	int encoder_config_result = apply_encoder_to_profile(
		active_profile_name, enc.encoder_id, cqp);
	if (active_config && encoder_config_result == 0) {
		config_set_string(active_config, "AdvOut", "RecEncoder",
				  enc.encoder_id);
		/* Issue 043/066: the streaming encoder follows the H.264 probe,
		 * not the recording one, so pushing keeps the compatible codec
		 * even though recording now prefers HEVC. */
		encoder_probe_result_t stream_enc =
			probe_h264_record_encoder();
		config_set_string(active_config, "AdvOut", "Encoder",
				  stream_enc.encoder_id);
	}
	/* Issue 073: the streaming slot's settings (CBR + target bitrate) live
	 * in streamEncoder.json, which the probe above does not touch. Write it
	 * under the same repair gate so both slots stay in lockstep. */
	if (encoder_config_result == 0)
		apply_stream_encoder_to_profile(active_profile_name);

	char recordings_path[512];
	get_portable_path(recordings_path, sizeof(recordings_path), "recordings");
	apply_record_path_to_profile(active_profile_name, recordings_path);
	apply_record_path_to_config(active_config, recordings_path);
	if (active_config)
		config_save_safe(active_config, "tmp", nullptr);

	bool show_welcome = first_run || g_show_first_run_dialog;

	/* Issue 075 (ADR 0009): the installer-driven default replacement. Runs
	 * after the encoder probe above so the re-probe's results are what the
	 * migration leaves behind. The main window reads DockState and
	 * JavaDetectionLenient after this function returns, so the replacement
	 * takes effect on this very launch. */
	if (g_installer_migration_needed) {
		config_t *global_config = qApp ? GetGlobalConfig() : nullptr;
		if (global_config) {
			apply_packaged_default_layout(global_config);
			/* The one deliberate exception to preset semantics: the
			 * migration forces lenient even over an explicit 严格. */
			config_set_bool(global_config, "General",
					"JavaDetectionLenient", true);
			config_set_int(global_config, "OBSPT",
				       "InstallerMigrationVersion",
				       OBSPT_INSTALLER_MIGRATION_VERSION);
			config_save_safe(global_config, "tmp", nullptr);
			blog(LOG_INFO,
			     "[OBS-PT] installer-driven default replacement applied "
			     "(layout, encoder, Java detection)");
		}
		g_installer_migration_needed = false;
	}

	if (g_video_color_migration_needed)
		g_video_color_migration_needed =
			!migrate_video_colors(active_config);

	g_late_bootstrap_needed = false;
	g_show_first_run_dialog = false;

	if (out_is_software)
		*out_is_software = enc.is_software_fallback;
	return show_welcome;
}
