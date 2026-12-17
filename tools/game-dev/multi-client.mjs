import fs from 'node:fs';
import path from 'node:path';
import { spawn } from 'node:child_process';

function resolveToken(opts) {
  if (opts.token) return opts.token;
  if (opts.dataDir) {
    const p = path.join(path.resolve(opts.dataDir), 'admin-token.txt');
    if (fs.existsSync(p)) return fs.readFileSync(p, 'utf8').trim();
  }
  return null;
}

export function planMultiClientLaunches(count, opts = {}) {
  const n = Math.max(1, Math.min(8, Number(count) || 2));
  const prefix = opts.prefix || 'CoopTester';
  const connect = opts.connect || '127.0.0.1:7002';
  const clientExe = opts.clientExe || 'client-cpp/build/morgana_client.exe';
  const plans = [];
  for (let i = 1; i <= n; i++) {
    const username = `${prefix}${i}`;
    plans.push({
      index: i,
      username,
      character: username,
      clientExe,
      connect,
    });
  }
  return plans;
}

async function adminCall(adminUrl, token, reqPath, method = 'GET', body = undefined) {
  const resp = await fetch(`${adminUrl.replace(/\/$/, '')}${reqPath}`, {
    method,
    headers: {
      Authorization: `Bearer ${token}`,
      ...(body ? { 'Content-Type': 'application/json' } : {}),
    },
    body: body ? JSON.stringify(body) : undefined,
  });
  const text = await resp.text();
  let json = null;
  try { json = JSON.parse(text); } catch { /* ignore */ }
  return { ok: resp.ok, status: resp.status, json, text };
}

/**
 * Provisions N tester accounts/characters via Admin API, mints one-time tickets,
 * and launches N detached client instances (unless `opts.dryRun` is true).
 */
export async function launchMultiClient(count, opts = {}) {
  const plans = planMultiClientLaunches(count, opts);
  if (opts.dryRun) {
    return { dryRun: true, launched: plans };
  }

  const adminUrl = opts.adminUrl || 'http://127.0.0.1:7003';
  const token = resolveToken(opts);
  if (!token) {
    throw new Error('multi-client requires --token or --data <server-data-dir>');
  }

  const exe = path.resolve(opts.clientExe || 'client-cpp/build/morgana_client.exe');
  if (!fs.existsSync(exe)) {
    throw new Error(`Client executable not found: ${exe}`);
  }

  const launched = [];
  for (const p of plans) {
    await adminCall(adminUrl, token, '/api/accounts', 'POST', { username: p.username, password: `dev_${p.username}_pass` });
    await adminCall(adminUrl, token, '/api/characters', 'POST', {
      account: p.username,
      name: p.character,
      classId: Number(opts.classId ?? 1),
      spriteId: Number(opts.spriteId ?? 1),
    });
    const ticketRes = await adminCall(adminUrl, token, '/api/tickets', 'POST', { username: p.username, ttlSeconds: 300 });
    if (!ticketRes.ok || !ticketRes.json?.ticket) {
      throw new Error(`Failed to mint ticket for ${p.username}: ${ticketRes.text}`);
    }
    const args = ['--connect', p.connect, '--ticket', ticketRes.json.ticket];
    const child = spawn(exe, args, { detached: true, stdio: 'ignore' });
    child.unref();
    launched.push({ ...p, pid: child.pid, ticket: ticketRes.json.ticket });
  }

  return { dryRun: false, launched };
}
