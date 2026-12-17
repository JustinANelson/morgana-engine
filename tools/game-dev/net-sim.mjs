import net from 'node:net';

function mulberry32(seed) {
  let a = (seed >>> 0) || 1;
  return function next() {
    a |= 0;
    a = (a + 0x6d2b79f5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

/**
 * Starts a synthetic latency/jitter/packet-drop TCP proxy (works for TCP and WebSocket traffic).
 */
export function startNetSim(opts = {}) {
  const listenPort = Number(opts.listenPort ?? 0);
  const listenHost = opts.listenHost || '127.0.0.1';
  const targetHost = opts.targetHost || '127.0.0.1';
  const targetPort = Number(opts.targetPort);
  if (!Number.isInteger(targetPort) || targetPort <= 0) {
    throw new Error('net-sim requires a valid targetPort');
  }

  const latencyMs = Math.max(0, Number(opts.latencyMs ?? 0));
  const jitterMs = Math.max(0, Number(opts.jitterMs ?? 0));
  const dropRate = Math.max(0, Math.min(1, Number(opts.dropRate ?? 0)));
  const rng = mulberry32(opts.seed ?? 1337);

  const stats = {
    connections: 0,
    bytesUp: 0,
    bytesDown: 0,
    chunksDropped: 0,
  };

  const activeSockets = new Set();

  function forwardWithDelay(src, dst, isUpstream) {
    src.on('data', (chunk) => {
      if (isUpstream) stats.bytesUp += chunk.length;
      else stats.bytesDown += chunk.length;

      if (dropRate > 0 && rng() < dropRate) {
        stats.chunksDropped++;
        return;
      }

      const delay = latencyMs + (jitterMs > 0 ? Math.round((rng() * 2 - 1) * jitterMs) : 0);
      const safeDelay = Math.max(0, delay);
      if (safeDelay === 0) {
        if (!dst.destroyed && dst.writable) dst.write(chunk);
      } else {
        setTimeout(() => {
          if (!dst.destroyed && dst.writable) dst.write(chunk);
        }, safeDelay);
      }
    });
  }

  const server = net.createServer((clientSock) => {
    stats.connections++;
    activeSockets.add(clientSock);
    const upstream = net.connect({ host: targetHost, port: targetPort });
    activeSockets.add(upstream);

    forwardWithDelay(clientSock, upstream, true);
    forwardWithDelay(upstream, clientSock, false);

    const cleanup = () => {
      activeSockets.delete(clientSock);
      activeSockets.delete(upstream);
      if (!clientSock.destroyed) clientSock.destroy();
      if (!upstream.destroyed) upstream.destroy();
    };
    clientSock.on('error', cleanup);
    upstream.on('error', cleanup);
    clientSock.on('close', cleanup);
    upstream.on('close', cleanup);
  });

  return new Promise((resolve, reject) => {
    server.on('error', reject);
    server.listen(listenPort, listenHost, () => {
      const addr = server.address();
      resolve({
        server,
        port: addr.port,
        host: listenHost,
        stats,
        close() {
          for (const s of activeSockets) {
            if (!s.destroyed) s.destroy();
          }
          return new Promise((res) => server.close(() => res()));
        },
      });
    });
  });
}
