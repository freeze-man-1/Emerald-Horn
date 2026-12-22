"""Builds docs/progress/index.html from progress.json. Run it after editing the JSON."""
import html, json, pathlib
here = pathlib.Path(__file__).parent
d = json.loads((here / 'progress.json').read_text())
e = html.escape
items = [i for c in d['categories'] for i in c['items']]
count = {k: sum(i[0] == k for i in items) for k in d['status']}
SCALE = '<svg viewBox="0 0 40 46" aria-hidden="true"><path class="b" d="M2 2H38V22Q38 38 20 45Q2 38 2 22Z"/><path class="s" d="M20 2H38V22Q38 38 20 45Z"/></svg>'
rows = ''.join(
    f'<a class="row" href="#c{n}"><span>{e(c["name"])}</span><span class="scales">' +
    ''.join(f'<i class="{i[0]}" title="{e(i[1])}: {e(d["status"][i[0]])}">{SCALE}</i>' for i in c['items']) +
    f'</span><b>{sum(i[0] == "done" for i in c["items"])} of {len(c["items"])}</b></a>'
    for n, c in enumerate(d['categories']))
key = ''.join(f'<li><i class="{k}">{SCALE}</i>{e(v)} <b>{count[k]}</b></li>' for k, v in d['status'].items())
def section(n, c):
    groups = ''.join(
        f'<div class="g"><h3><i class="{k}">{SCALE}</i>{e(v)}</h3><ul>' +
        ''.join(f'<li><strong>{e(i[1])}</strong>{"<p>" + e(i[2]) + "</p>" if i[2] else ""}</li>' for i in c['items'] if i[0] == k) + '</ul></div>'
        for k, v in d['status'].items() if any(i[0] == k for i in c['items']))
    return f'<section id="c{n}"><header><h2>{e(c["name"])}</h2><p>{e(c["about"])}</p></header><div>{groups}</div></section>'
page = f'''<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Emerald Dragon port progress</title>
<meta name="claude:search" content="Progress report for the Emerald Dragon PC port. Every piece of work appears as a dragon scale, grouped by category and coloured by status: done, partly done, understood, or to do. Below are the details for each category and the next steps. A project tracker or roadmap.">
<link href="https://fonts.googleapis.com/css2?family=Alegreya+Sans:wght@400;500;700&family=Alegreya:wght@700;800&display=swap" rel="stylesheet">
<style>
:root{{color-scheme:light dark;--bg:light-dark(#fff,#0c1512);--ink:light-dark(#10201a,#e9f3ee);--soft:light-dark(#4b5f56,#a3b8ae);--line:light-dark(#d5dfda,#25362f);
--field:#00573f;--done:#19c37d;--part:#f2c230;--mapped:#7f8cff;--todo:light-dark(#c9d3ce,#3a4a43)}}
:root[data-theme=light]{{color-scheme:light}}:root[data-theme=dark]{{color-scheme:dark}}
*{{box-sizing:border-box;min-width:0}}html{{scroll-padding-top:16px}}
body{{margin:0;background:var(--bg);color:var(--ink);font:17px/1.5 "Alegreya Sans",system-ui,sans-serif;overflow-x:clip}}
h1,h2{{font-family:Alegreya,Georgia,serif;line-height:1.05;margin:0;text-wrap:balance}}p{{margin:0}}ul{{list-style:none;margin:0;padding:0}}
.band{{padding:clamp(28px,4vw,56px) max(5vw,16px)}}.in{{max-width:1160px;margin:auto}}
i{{display:inline-block;width:18px;flex:none}}i svg{{display:block;width:100%}}.s{{fill:#0002}}
.done .b{{fill:var(--done)}}.part .b{{fill:var(--part)}}.mapped .b{{fill:var(--mapped)}}.todo .b{{fill:var(--todo)}}
@media(prefers-reduced-motion:reduce){{*{{transition:none!important}}}}
</style></head><body>
<style>
.top{{background:var(--field);color:#fff}}.top .todo .b{{fill:#0b7a5a}}h1{{font-size:clamp(32px,5vw,50px);font-weight:800;max-width:18ch}}
.top>.in>p{{margin:12px 0 26px;max-width:60ch;color:#d3ebe0}}
.row{{display:grid;grid-template-columns:200px minmax(0,1fr) 64px;gap:16px;align-items:center;padding:7px 0;color:#fff;text-decoration:none;border-top:1px solid #ffffff2e;font-weight:500}}
.row:hover span:first-child{{text-decoration:underline}}.row:focus-visible{{outline:3px solid #fff;outline-offset:3px}}
.scales{{display:flex;flex-wrap:wrap;gap:4px}}.scales i{{width:clamp(20px,2.6vw,30px)}}.row b{{text-align:right;font-variant-numeric:tabular-nums}}
.key{{display:flex;flex-wrap:wrap;gap:8px 24px;margin-top:22px}}.key li{{display:flex;gap:8px;align-items:center}}
@media(max-width:640px){{.row{{grid-template-columns:1fr auto;gap:6px 12px}}.scales{{grid-row:2;grid-column:1/-1}}}}
</style>
<div class="band top"><div class="in"><h1>{count["done"]} of {len(items)} pieces of the Emerald Dragon port are done</h1>
<p>Each scale is one piece of work. Pieces differ a lot in size, so the count shows coverage, not hours left. Updated {e(d["updated"])}.</p>
{rows}<ul class="key">{key}</ul></div></div>
<style>
.next{{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:32px;margin-top:22px}}.next li{{border-top:4px solid var(--ink);padding-top:12px}}
.next span{{color:var(--soft)}}.next strong{{display:block;font-size:21px;line-height:1.2;margin:2px 0 8px}}h2{{font-size:clamp(26px,3vw,34px)}}
@media(max-width:760px){{.next{{grid-template-columns:1fr;gap:22px}}}}
</style>
<div class="band"><div class="in"><h2>What happens next</h2><ul class="next">{''.join(f"<li><span>{e(a)}</span><strong>{e(b)}</strong><p>{e(t)}</p></li>" for a, b, t in d["next"])}</ul></div></div>
<style>
section{{display:grid;grid-template-columns:270px minmax(0,1fr);gap:24px 48px;padding:34px 0;border-top:1px solid var(--line)}}header p{{color:var(--soft);margin-top:8px}}
.g+.g{{margin-top:24px}}h3{{display:flex;gap:9px;align-items:center;font-size:17px;margin:0 0 8px}}.g ul{{columns:2;column-gap:36px}}.g li{{break-inside:avoid;padding:0 0 12px 27px}}.g li p{{color:var(--soft);font-size:16px;line-height:1.35}}
@media(max-width:860px){{section{{grid-template-columns:1fr}}}}@media(max-width:560px){{.g ul{{columns:1}}}}
</style>
<div class="band" style="padding-top:0"><div class="in">{''.join(section(n, c) for n, c in enumerate(d["categories"]))}</div></div>
<style>
.proof{{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:28px;margin-top:22px}}.proof b{{display:block;font:800 clamp(30px,4vw,46px)/1 Alegreya,Georgia,serif;margin-bottom:8px}}.proof li{{color:#d3ebe0}}.proof b{{color:#fff}}
@media(max-width:760px){{.proof{{grid-template-columns:1fr 1fr}}}}
</style>
<div class="band top"><div class="in"><h2>How we know the rewritten code is right</h2><ul class="proof">{''.join(f"<li><b>{e(a)}</b>{e(b)}</li>" for a, b in d["proof"])}</ul></div></div>
</body></html>'''
(here / 'index.html').write_text(page)
print(count, len(items))
