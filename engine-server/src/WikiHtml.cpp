#include "morgana/server/WikiHtml.hpp"

#include <cstdio>

namespace morgana::server::wiki {

namespace {

std::string formatDoubleCompact(double v) {
    if (v == static_cast<double>(static_cast<int64_t>(v))) {
        return std::to_string(static_cast<int64_t>(v));
    }
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.10g", v);
    return buf;
}

} // namespace

std::string WikiHtml::esc(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (char c : text) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

std::string WikiHtml::link(std::string_view href, std::string_view text) {
    return "<a href=\"" + esc(href) + "\">" + esc(text) + "</a>";
}

WikiCell WikiHtml::cell(std::string_view text, std::optional<double> sortNum, std::string_view cls) {
    return WikiCell{esc(text), sortNum.has_value() ? std::optional<std::string>(formatDoubleCompact(*sortNum)) : std::nullopt, std::string(cls)};
}

WikiCell WikiHtml::cellInt(std::string_view text, int64_t sortNum, std::string_view cls) {
    return WikiCell{esc(text), std::to_string(sortNum), std::string(cls)};
}

WikiCell WikiHtml::rawCell(std::string html, std::optional<double> sortNum, std::string_view cls) {
    return WikiCell{std::move(html), sortNum.has_value() ? std::optional<std::string>(formatDoubleCompact(*sortNum)) : std::nullopt, std::string(cls)};
}

WikiCell WikiHtml::numInt(int64_t value, std::string_view cls) {
    const std::string s = std::to_string(value);
    return WikiCell{s, s, std::string(cls)};
}

WikiCell WikiHtml::numDouble(double value, std::string_view cls) {
    const std::string s = formatDoubleCompact(value);
    return WikiCell{s, s, std::string(cls)};
}

std::string WikiHtml::table(
    const std::vector<std::string>& headers,
    const std::vector<std::vector<WikiCell>>& rows,
    std::string_view id,
    bool filterable
) {
    std::string out;
    if (filterable && rows.size() > 8) {
        out += "<input class=\"filter\" type=\"search\" placeholder=\"Filter " +
               std::to_string(rows.size()) + " rows...\" data-table=\"" + std::string(id) +
               "\" aria-label=\"Filter table\">";
    }
    out += "<div class=\"scroll\"><table class=\"data\" id=\"" + std::string(id) + "\"><thead><tr>";
    for (const auto& h : headers) {
        out += "<th scope=\"col\" tabindex=\"0\">" + esc(h) + "</th>";
    }
    out += "</tr></thead><tbody>";
    for (const auto& row : rows) {
        out += "<tr>";
        for (const auto& c : row) {
            out += "<td";
            if (!c.cls.empty()) out += " class=\"" + c.cls + "\"";
            if (c.sort.has_value()) out += " data-sort=\"" + esc(*c.sort) + "\"";
            out += ">" + c.html + "</td>";
        }
        out += "</tr>";
    }
    out += "</tbody></table></div>";
    return out;
}

std::string WikiHtml::facts(const std::vector<std::pair<std::string, std::string>>& rows) {
    std::string out = "<dl class=\"facts\">";
    for (const auto& [k, v] : rows) {
        out += "<dt>" + esc(k) + "</dt><dd>" + v + "</dd>";
    }
    out += "</dl>";
    return out;
}

const std::vector<std::pair<std::string_view, std::string_view>>& WikiHtml::nav() {
    static const std::vector<std::pair<std::string_view, std::string_view>> kNav = {
        {"index.html", "Home"}, {"items.html", "Items"}, {"monsters.html", "Monsters"}, {"npcs.html", "NPCs"},
        {"spells.html", "Spells"}, {"quests.html", "Quests"}, {"recipes.html", "Recipes"}, {"shops.html", "Shops"},
        {"resources.html", "Resources"}, {"maps.html", "Maps"}, {"classes.html", "Classes"}, {"balance.html", "Balance"}
    };
    return kNav;
}

std::string WikiHtml::page(
    std::string_view title,
    std::string_view gameName,
    std::string_view current,
    std::string_view body
) {
    std::string out;
    out += "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\">";
    out += "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">";
    out += "<title>" + esc(title) + " - " + esc(gameName) + " Wiki</title>";
    out += "<link rel=\"stylesheet\" href=\"wiki.css\"></head><body>";
    out += "<header><a class=\"brand\" href=\"index.html\">" + esc(gameName) + " Wiki</a>";
    out += "<input id=\"search\" type=\"search\" placeholder=\"Search everything...\" autocomplete=\"off\" aria-label=\"Search the wiki\">";
    out += "<div id=\"results\" hidden></div></header><nav>";
    for (const auto& [href, label] : nav()) {
        out += "<a href=\"" + std::string(href) + "\"";
        if (href == current) out += " class=\"here\"";
        out += ">" + esc(label) + "</a>";
    }
    out += "</nav><main><h1>" + esc(title) + "</h1>";
    out += body;
    out += "</main><footer>Generated from the game's data files. Numbers are computed from them; nothing here is typed by hand.</footer>";
    out += "<script src=\"search-index.js\"></script><script src=\"wiki.js\"></script></body></html>";
    return out;
}

const char* WikiHtml::css() {
    return R"css(
:root{--bg:#fafaf7;--fg:#1c1c1a;--muted:#6b6b63;--line:#d9d8d0;--card:#fff;--accent:#8a4b12;--good:#1d7a3a;--warn:#a05a00;--bad:#b3261e}
@media (prefers-color-scheme:dark){:root{--bg:#16161a;--fg:#e8e6df;--muted:#9a988f;--line:#34343a;--card:#1e1e24;--accent:#e0a263;--good:#6cc58a;--warn:#e0a263;--bad:#f2837c}}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--fg);font:15px/1.5 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
header{display:flex;gap:16px;align-items:center;padding:10px 16px;border-bottom:1px solid var(--line);background:var(--card);position:relative;flex-wrap:wrap}
.brand{font-weight:700;font-size:18px;color:var(--accent);text-decoration:none}
#search{flex:1;min-width:180px;max-width:420px;padding:7px 10px;border:1px solid var(--line);border-radius:6px;background:var(--bg);color:var(--fg)}
#results{position:absolute;top:100%;left:16px;right:16px;max-width:560px;background:var(--card);border:1px solid var(--line);border-radius:6px;z-index:5;max-height:60vh;overflow:auto;box-shadow:0 8px 24px rgba(0,0,0,.2)}
#results a{display:flex;justify-content:space-between;gap:12px;padding:6px 12px;text-decoration:none;color:var(--fg)}
#results a:hover,#results a:focus{background:var(--bg)}
#results small{color:var(--muted)}
nav{display:flex;flex-wrap:wrap;gap:4px 14px;padding:8px 16px;border-bottom:1px solid var(--line)}
nav a{color:var(--muted);text-decoration:none;padding:2px 0;border-bottom:2px solid transparent}
nav a.here,nav a:hover{color:var(--fg);border-bottom-color:var(--accent)}
main{max-width:1200px;margin:0 auto;padding:16px}
h1{margin:.2em 0 .6em;font-size:26px}h2{margin:1.6em 0 .5em;font-size:19px;border-bottom:1px solid var(--line);padding-bottom:4px}
a{color:var(--accent)}
.scroll{overflow-x:auto}
table.data{border-collapse:collapse;width:100%;background:var(--card);font-size:14px}
table.data th,table.data td{padding:5px 9px;border-bottom:1px solid var(--line);text-align:left;vertical-align:top}
table.data th{cursor:pointer;white-space:nowrap;position:sticky;top:0;background:var(--card);user-select:none}
table.data th.asc::after{content:" \25B2";font-size:10px}table.data th.desc::after{content:" \25BC";font-size:10px}
table.data tbody tr:hover{background:rgba(128,128,128,.1)}
table.data td.num{font-variant-numeric:tabular-nums}
.filter{margin:0 0 8px;padding:6px 10px;width:100%;max-width:320px;border:1px solid var(--line);border-radius:6px;background:var(--card);color:var(--fg)}
dl.facts{display:grid;grid-template-columns:max-content 1fr;gap:3px 18px;background:var(--card);border:1px solid var(--line);border-radius:8px;padding:10px 14px}
dl.facts dt{color:var(--muted)}dl.facts dd{margin:0}
.muted{color:var(--muted)}.good{color:var(--good)}.warn{color:var(--warn)}.bad{color:var(--bad)}
.pill{display:inline-block;padding:0 7px;border:1px solid var(--line);border-radius:10px;font-size:12px;color:var(--muted)}
.cards{display:grid;grid-template-columns:repeat(auto-fill,minmax(180px,1fr));gap:10px}
.card{background:var(--card);border:1px solid var(--line);border-radius:8px;padding:10px 14px;text-decoration:none;color:var(--fg)}
.card b{display:block;font-size:22px}
img.map{max-width:100%;image-rendering:pixelated;border:1px solid var(--line);border-radius:6px;background:#000}
.note{background:var(--card);border-left:4px solid var(--accent);padding:8px 12px;border-radius:4px;margin:10px 0}
footer{max-width:1200px;margin:24px auto;padding:0 16px;color:var(--muted);font-size:13px}
@media (max-width:640px){main{padding:10px}h1{font-size:22px}}
)css";
}

const char* WikiHtml::js() {
    return R"js(
(function(){
  function val(td){var s=td.getAttribute('data-sort');return s===null?td.textContent.trim():s;}
  function cmp(a,b){var x=parseFloat(a),y=parseFloat(b);if(!isNaN(x)&&!isNaN(y)&&String(x)===a.trim()&&String(y)===b.trim())return x-y;return a.localeCompare(b,undefined,{numeric:true,sensitivity:'base'});}
  function sortBy(table,idx,th){
    var dir=th.classList.contains('asc')?-1:1;
    table.querySelectorAll('th').forEach(function(h){h.classList.remove('asc','desc');});
    th.classList.add(dir===1?'asc':'desc');
    var body=table.tBodies[0],rows=Array.prototype.slice.call(body.rows);
    rows.sort(function(r1,r2){return dir*cmp(val(r1.cells[idx]),val(r2.cells[idx]));});
    rows.forEach(function(r){body.appendChild(r);});
  }
  document.querySelectorAll('table.data').forEach(function(t){
    t.querySelectorAll('th').forEach(function(th,i){
      th.addEventListener('click',function(){sortBy(t,i,th);});
      th.addEventListener('keydown',function(e){if(e.key==='Enter'||e.key===' '){e.preventDefault();sortBy(t,i,th);}});
    });
  });
  document.querySelectorAll('input.filter').forEach(function(inp){
    inp.addEventListener('input',function(){
      var q=inp.value.toLowerCase(),t=document.getElementById(inp.getAttribute('data-table'));
      Array.prototype.forEach.call(t.tBodies[0].rows,function(r){r.hidden=q&&r.textContent.toLowerCase().indexOf(q)<0;});
    });
  });
  var box=document.getElementById('search'),out=document.getElementById('results');
  if(box&&window.WIKI_INDEX){
    box.addEventListener('input',function(){
      var q=box.value.trim().toLowerCase();
      if(!q){out.hidden=true;return;}
      var hits=window.WIKI_INDEX.filter(function(e){return e[1].toLowerCase().indexOf(q)>=0;}).slice(0,25);
      out.innerHTML='';
      hits.forEach(function(e){var a=document.createElement('a');a.href=e[2];
        var n=document.createElement('span');n.textContent=e[1];var k=document.createElement('small');k.textContent=e[0];
        a.appendChild(n);a.appendChild(k);out.appendChild(a);});
      if(!hits.length){var p=document.createElement('p');p.className='muted';p.style.padding='6px 12px';p.textContent='Nothing found.';out.appendChild(p);}
      out.hidden=false;
    });
    document.addEventListener('click',function(e){if(!out.contains(e.target)&&e.target!==box)out.hidden=true;});
  }
})();
)js";
}

} // namespace morgana::server::wiki
