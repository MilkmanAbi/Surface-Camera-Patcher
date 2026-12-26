# Builds docs/technical.html from the .md files in docs. Run it after changing them. Needs: pip install markdown
import pathlib, re, markdown
docs = pathlib.Path(__file__).resolve().parent.parent / "docs"
pages = ["smear", "raw", "windows", "stuck-camera", "denoiser"]
out, toc = [], []
for p in pages:
    h = markdown.markdown((docs / f"{p}.md").read_text(encoding="utf-8"), extensions=["tables", "sane_lists"])
    title = re.search(r"<h1>(.*?)</h1>", h)[1]; toc.append(f'<li><a href="#{p}">{title}</a></li>')
    for a, b in ((2, 3), (1, 2)): h = h.replace(f"<h{a}>", f"<h{b}>").replace(f"</h{a}>", f"</h{b}>")
    h = re.sub(r'href="([a-z-]+)\.md"', r'href="#\1"', h).replace("<table>", '<div class="table"><table>').replace("</table>", "</table></div>")
    out.append(f'<section id="{p}">\n{h}\n</section>')
t = (docs / "technical.template.html").read_text(encoding="utf-8").replace("<!--toc-->", "\n".join(toc)).replace("<!--docs-->", "\n".join(out))
(docs / "technical.html").write_text(t, encoding="utf-8", newline="\n")
