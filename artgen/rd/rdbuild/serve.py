"""`rd-build serve`: a local pick page. Lists every asset's keyframes with ranked candidates, the picked frame and
the identity reference side by side; Pick writes the lock file and copies the frame into art-src (same as `pick`).

Binds to 127.0.0.1 only. Images are served only from inside the project folder.
"""

from __future__ import annotations

import json
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

from .spec import Project, load_asset

PAGE = r"""<!DOCTYPE html><html><head><meta charset=utf-8><title>rd-build pick</title><style>
body{background:#15161c;color:#dde;font:13px system-ui;margin:0}
header{padding:10px 18px;background:#1e2029;position:sticky;top:0;z-index:2;display:flex;gap:12px;align-items:center}
select,button{background:#2a2d3a;color:#eef;border:1px solid #444a5e;padding:5px 9px;border-radius:4px}
main{padding:14px 18px} h2{margin:18px 0 6px;font-size:15px} .caption{color:#99a;max-width:1100px}
.grid{display:flex;flex-wrap:wrap;gap:10px} .card{background:#1e2029;border:1px solid #333849;border-radius:6px;padding:6px;width:212px}
.card.best{border-color:#42f0ea} .card.picked{border-color:#e8c060;box-shadow:0 0 0 2px #e8c060}
.card img{width:192px;height:192px;image-rendering:pixelated;background:repeating-conic-gradient(#262834 0 25%,#2e3140 0 50%) 0 0/24px 24px;display:block;margin:auto}
.meta{font-size:11px;color:#aab;min-height:30px} .notes{color:#f9a} .refs{display:flex;gap:10px;margin-bottom:8px}
.refs figure{margin:0;text-align:center;color:#99a} .refs img{width:128px;height:128px;image-rendering:pixelated;background:#262834}
</style></head><body><header><b>rd-build</b><select id=asset></select><span id=status></span></header><main id=main></main>
<script>
let state=null;
async function load(){state=await (await fetch('api/state')).json();const s=document.getElementById('asset');
 const cur=s.value;s.innerHTML=state.assets.map(a=>`<option>${a.name}</option>`).join('');if(cur)s.value=cur;render();}
function img(p){return 'img?p='+encodeURIComponent(p)+'&t='+Date.now()}
function render(){const a=state.assets.find(x=>x.name===document.getElementById('asset').value)||state.assets[0];if(!a)return;
 let h='';for(const k of a.keys){h+=`<h2>${a.name} / ${k.key} <small>(${k.view})</small> ${k.picked?'&#10003; picked':''} ${k.stale?'<span class=notes>caption changed</span>':''}</h2>`;
 h+=`<div class=caption>${k.caption}</div><div class=refs>`;
 if(k.picked)h+=`<figure><img src="${img(k.picked)}"><figcaption>picked</figcaption></figure>`;
 if(k.ref)h+=`<figure><img src="${img(k.ref)}"><figcaption>identity reference</figcaption></figure>`;
 h+='</div><div class=grid>';k.cands.forEach((c,i)=>{h+=`<div class="card ${i==0?'best':''} ${c.file===k.pickedFrom?'picked':''}"><img src="${img(c.path)}">
 <div class=meta>${c.file} &middot; penalty ${c.score.penalty} &middot; h ${c.score.height} &middot; sym ${c.score.symmetry}${c.score.identity!=null?' &middot; id '+c.score.identity:''}
 <div class=notes>${c.score.notes.join('; ')}</div></div><button onclick="pick('${a.name}','${k.key}','${c.file}')">Pick</button></div>`});
 if(!k.cands.length)h+=`<div class=meta>No candidates yet: <code>rd_build.py explore ${a.name} --key ${k.key}</code></div>`;
 h+='</div>';}document.getElementById('main').innerHTML=h;}
async function pick(asset,key,file){const r=await fetch('api/pick',{method:'POST',body:JSON.stringify({asset,key,file})});
 document.getElementById('status').textContent=(await r.json()).message;await load();}
document.getElementById('asset').onchange=render;load();
</script></body></html>"""


def _state(project: Project) -> dict:
    from .cli import _cand_dir, _load_scores

    assets = []
    for p in project.all_assets():
        a = load_asset(p, project)
        lock = a.lock().get("keyframes", {})
        keys = []
        for k, kf in a.keyframes.items():
            d = _cand_dir(a, k)
            scores = _load_scores(d)
            cands = sorted(({"file": f, "path": str(d / f), **m} for f, m in scores.items() if (d / f).is_file()),
                           key=lambda c: c["score"]["penalty"])
            ref_key = a.raw.get("identityFrom", "down")
            keys.append({
                "key": k, "view": kf.view, "caption": a.caption(k), "cands": cands[:48],
                "picked": str(a.raw_path(k)) if a.raw_path(k).is_file() else None,
                "pickedFrom": lock.get(k, {}).get("candidate"),
                "ref": str(a.raw_path(ref_key)) if k != ref_key and a.raw_path(ref_key).is_file() else None,
                "stale": k in a.stale_keys(),
            })
        assets.append({"name": a.name, "keys": keys})
    return {"assets": assets}


def serve(project: Project, port: int = 7071) -> int:
    root = project.root.resolve()

    class H(BaseHTTPRequestHandler):
        def log_message(self, *a):  # quiet
            pass

        def _send(self, code: int, body: bytes, ctype: str) -> None:
            self.send_response(code)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            u = urlparse(self.path)
            if u.path in ("/", "/index.html"):
                return self._send(200, PAGE.encode(), "text/html; charset=utf-8")
            if u.path == "/api/state":
                return self._send(200, json.dumps(_state(project)).encode(), "application/json")
            if u.path == "/img":
                p = Path(parse_qs(u.query).get("p", [""])[0]).resolve()
                if root not in p.parents or p.suffix.lower() != ".png" or not p.is_file():
                    return self._send(404, b"not found", "text/plain")
                return self._send(200, p.read_bytes(), "image/png")
            return self._send(404, b"not found", "text/plain")

        def do_POST(self):
            if urlparse(self.path).path != "/api/pick":
                return self._send(404, b"not found", "text/plain")
            from .cli import _rescore, pick

            body = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0))) or b"{}")
            try:
                a = load_asset(project.asset_path(body["asset"]), project)
                dest = pick(a, body["key"], body["file"])
                for k in a.keyframes:
                    if k != body["key"]:
                        _rescore(a, k)
                msg = f"picked {body['file']} for {a.name}/{body['key']} -> {dest.relative_to(root)}"
                code = 200
            except Exception as e:  # noqa: BLE001 - reported to the page
                msg, code = f"error: {e}", 400
            return self._send(code, json.dumps({"message": msg}).encode(), "application/json")

    srv = ThreadingHTTPServer(("127.0.0.1", port), H)
    print(f"rd-build pick page on http://localhost:{port}/  (project {root})")
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
    return 0
