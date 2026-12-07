/**
 * Sentinel Node: Google Drive upload endpoint (Google Apps Script web app).
 *
 * The node POSTs each file as base64 text to this script's /exec URL with
 *   ?token=...&name=...&folder=...&mime=...
 * and the script saves it into Drive under ROOT_FOLDER_NAME/<folder>/.
 *
 * Setup (once):
 *   1. Go to https://script.google.com, create a new project, paste this file.
 *   2. Set TOKEN below to a long random string. Put the same string in the
 *      firmware's CONFIG_SN_DRIVE_TOKEN.
 *   3. Deploy > New deployment > type "Web app".
 *        Execute as: Me
 *        Who has access: Anyone
 *      Authorize when asked. Copy the Web app URL (ends in /exec) into
 *      CONFIG_SN_DRIVE_URL.
 *   4. After editing this script, use Deploy > Manage deployments > Edit >
 *      Version: New version, so the same URL serves the new code.
 *
 * "Anyone" only means the URL can be called without a Google login; files are
 * written to your Drive, and requests without the right token are refused.
 */

const TOKEN = 'CHANGE-ME-to-a-long-random-string';
const ROOT_FOLDER_NAME = 'Sentinel Node';

function doPost(e) {
  try {
    const p = e.parameter || {};
    if (TOKEN.indexOf('CHANGE-ME') === 0 || p.token !== TOKEN) {
      return reply_({ ok: false, error: 'bad token' });
    }
    const name = sanitize_(p.name || ('upload_' + Date.now()));
    const sub = sanitize_(p.folder || 'misc');
    const mime = p.mime || 'application/octet-stream';
    const bytes = Utilities.base64Decode(e.postData.contents);

    const folder = child_(child_(DriveApp.getRootFolder(), ROOT_FOLDER_NAME), sub);
    const file = folder.createFile(Utilities.newBlob(bytes, mime, name));
    return reply_({ ok: true, id: file.getId(), name: name, bytes: bytes.length });
  } catch (err) {
    return reply_({ ok: false, error: String(err) });
  }
}

/** Opening the URL in a browser shows that the endpoint is alive. */
function doGet() {
  return reply_({ ok: true, service: 'sentinel-node-drive', time: new Date().toISOString() });
}

function child_(parent, name) {
  const it = parent.getFoldersByName(name);
  return it.hasNext() ? it.next() : parent.createFolder(name);
}

function sanitize_(s) {
  return String(s).replace(/[^A-Za-z0-9._-]/g, '_').slice(0, 100);
}

function reply_(obj) {
  return ContentService.createTextOutput(JSON.stringify(obj))
    .setMimeType(ContentService.MimeType.JSON);
}
