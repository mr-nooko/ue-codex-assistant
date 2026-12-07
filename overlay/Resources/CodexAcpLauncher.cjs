// Launch the separately installed ACP adapter with the current user's Windows proxy.
const { execFileSync } = require('node:child_process');
const path = require('node:path');
const { pathToFileURL } = require('node:url');

function windowsProxy() {
  if (process.platform !== 'win32') return;
  const reg = path.join(process.env.SystemRoot, 'System32', 'reg.exe');
  const key = 'HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings';
  function value(name) {
    const text = execFileSync(reg, ['query', key, '/v', name], { windowsHide: true, encoding: 'utf8' });
    return text.match(/REG_(?:DWORD|SZ)\s+([^\r\n]+)/)?.[1]?.trim();
  }
  try {
    if (Number(value('ProxyEnable')) !== 1) return;
    const setting = value('ProxyServer');
    if (!setting) return;
    const entries = setting.includes('=') ? Object.fromEntries(setting.split(';').map(s => s.split('='))) : { https: setting, http: setting };
    for (const scheme of ['https', 'http']) {
      const server = entries[scheme] || entries.http;
      if (server && !process.env[scheme + '_proxy']) {
        process.env[scheme.toUpperCase() + '_PROXY'] = server.includes('://') ? server : 'http://' + server;
      }
    }
  } catch { /* No explicit Windows proxy is configured. */ }
}
windowsProxy();
const bypass = new Set((process.env.NO_PROXY || '').split(',').filter(Boolean));
for (const host of ['localhost','127.0.0.1','::1']) bypass.add(host);
process.env.NO_PROXY = [...bypass].join(',');
const entry = process.argv[2];
if (!entry || !path.isAbsolute(entry)) throw new Error('Codex ACP requires an absolute adapter path.');
process.argv = [process.execPath, entry, ...process.argv.slice(3)];
import(pathToFileURL(entry).href).catch(err => { console.error(err.message); process.exitCode = 1; });

