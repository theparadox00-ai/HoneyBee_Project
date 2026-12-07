#pragma once
#include <stdbool.h>

/* Upload one SD-card file to Google Drive through the Apps Script web app in
 * tools/drive_upload.gs. `folder` is a sub-folder name (e.g. "csv", "audio")
 * created under the script's root folder. WiFi must already be connected. */
bool drive_upload(const char *path, const char *remote_name,
                  const char *folder, const char *mime);
