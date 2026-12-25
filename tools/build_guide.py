#!/usr/bin/env python3
"""Builds the customer User Guide (docs/Ghost_User_Guide.md, .txt and .pdf).

Usage:  python3 tools/build_guide.py
Needs:  python3-markdown, pandoc (for the .txt) and Google Chrome (headless, for the .pdf).

The guide is the customer half of README.md, without the release history: the
"(new in 1.x)" markers and "New in 1.x:" preset lists are taken out, and the
developer sections (host notes, building, testing, layout) are left out. Its own
pages (install, quick start, the two views, troubleshooting) live here.

Look (LowKei house style for guides): a dark cover with the plugin's accent bar and
an Easy-view screenshot, light pages, Inter, dark navy table headers, a footer with
the guide's name and page numbers.
"""

import pathlib
import re
import subprocess
import tempfile

import markdown

ROOT = pathlib.Path(__file__).resolve().parent.parent
README = ROOT / "README.md"
OUT_MD = ROOT / "docs" / "Ghost_User_Guide.md"
ACCENT = "#1aa39b"

# README sections that go into the guide, in order (## headings, matched by prefix).
SECTIONS = ["At a glance", "The modules", "Ritual", "Scenes", "Solo and Delta", "Module presets", "Undo and Redo",
            "Conjure", "Key input", "Playing the interface", "Presets"]


def version() -> str:
    m = re.search(r"project\(Ghost VERSION ([0-9.]+)", (ROOT / "CMakeLists.txt").read_text())
    return m.group(1)


def preset_count() -> str:
    m = re.search(r"\*\*(\d+) factory presets\.\*\*", README.read_text())
    return m.group(1)


def readme_sections() -> dict:
    text = README.read_text()
    parts = re.split(r"(?m)^## ", text)
    out = {}
    for part in parts[1:]:
        title, _, body = part.partition("\n")
        out[title.strip()] = body
    return out


def strip_history(md: str) -> str:
    """Takes out what only a returning user needs: version markers and release lists."""
    md = re.sub(r"(?m)^New in 1\.\d+: .*\n\n?", "", md)                       # per-release preset lists
    md = re.sub(r" \((?:new|added|fixed) in (?:v?1\.\d+)[^)]*\)", "", md)     # "(new in 1.7)", "(new in 1.3; ...)"
    md = re.sub(r"\((?:new in 1\.\d+)[,;] ([^)]*)\)", r"(\1)", md)
    md = re.sub(r" \(new in 1\.\d+: ([^)]*)\)", r" (\1)", md)
    md = re.sub(r"(?i)(?<=\()\s*new in 1\.\d+[,;]?\s*", "", md)
    md = re.sub(r"(?i), new in 1\.\d+(?=\))", "", md)
    md = re.sub(r"\(\s*\)", "", md)
    md = re.sub(r"(?m)^\| \*\*(\w+)\*\* \| New in 1\.\d+\. ", r"| **\1** | ", md)
    md = re.sub(r"(?m)New in 1\.\d+\. ", "", md)
    for old, new in [(" 1.4 adds a second lane,", " A second lane,"), ("Ectoplasm sounds exactly as before.", "Ectoplasm works across the whole spectrum."),
                     ("(Speed in hertz, as before)", "(Speed in hertz)"), (" Room, Plate, Hall and Chamber sound exactly as before.", ""), (" for the category menu, as before.", " for the category menu.")]:
        md = md.replace(old, new)
    md = md.replace("](docs/images/", "](images/")
    md = re.sub(r"(?m)^---\s*$", "", md)                                       # README's rules between sections
    md = re.sub(r"\n{3,}", "\n\n", md)
    return md.strip() + "\n"


def guide_md() -> str:
    v, n = version(), preset_count()
    secs = readme_sections()
    body = []
    for want in SECTIONS:
        key = next(k for k in secs if k.startswith(want))
        title = re.sub(r" \((?:new|sidechain, new) in [^)]*\)", "", key)
        if title.startswith("Key input"): title = "Key input (sidechain)"
        body.append("## " + title + "\n\n" + strip_history(secs[key]))
    head = f"""# Ghost User Guide

**Haunted modulation, combo and special effects by LowKei Audio.**
VST3 and CLAP plugin plus a Windows standalone app, for Serato Studio, FL Studio, Ableton Live, Bitwig Studio, Reaper and other hosts.

Most effects work while you play. Ghost does its best work in the silence: stop playing and the sound you just made lingers, drifts and comes back to you.

| | |
|---|---|
| Version | {v} |
| Formats | VST3, CLAP and standalone app |
| System | Windows, 64-bit |
| Factory presets | {n} |
| Latency | 32 samples (0.7 ms at 48 kHz); more when Ectoplasm is in the chain |
| Sidechain input | Yes (optional) |

## Install

1. Close your DAW and run **Ghost-{v}-Windows-Setup.exe**.
2. Choose the plugins with the standalone app, or the plugins only.
3. Open your DAW and rescan your plugins. Ghost is listed under **LowKei Audio**.

Windows may show a SmartScreen notice the first time. Choose **More info > Run anyway**.

| Item | Location |
|---|---|
| VST3 | `Ghost.vst3` in `C:\\Program Files\\Common Files\\VST3` |
| CLAP | `Ghost.clap` in `C:\\Program Files\\Common Files\\CLAP` |
| Standalone app (optional) | `C:\\Program Files\\LowKei\\Ghost` |
| This guide | `Ghost_User_Guide.pdf` in `C:\\Program Files\\LowKei\\Ghost`, and **Ghost User Guide** in the Start menu |

To update, run the newer installer over the old version: your projects and presets keep working and sound the same. To remove Ghost, open **Windows Settings > Apps > Installed apps**.

### Add Ghost to your DAW

| DAW | Steps |
|---|---|
| **FL Studio** | Options > **Manage plugins** > **Find installed plugins**. Then add Ghost to a mixer insert slot. VST3 and CLAP both work; use one format per project. |
| **Serato Studio** | Setup (cog icon) > **Plugins**. Turn on **Default VST Folder** and click **Scan**. Show the FX panel for a deck or track, then drag Ghost onto an FX slot. Serato Studio uses the VST3. |
| **Ableton Live** | Options > Preferences > **Plug-Ins**. Turn on **Use VST3 Plug-In System Folders** and click **Rescan**. |
| **Reaper, Bitwig Studio** | Rescan in the plugin settings. VST3 and CLAP both work. |

**Coming from Ghost 1.0?** Your DAW lists this version as a new plugin, and the installer replaces 1.0. Projects saved with Ghost 1.0 still need version 1.0, and the two cannot be installed side by side.

## Quick start

![Easy view](images/guide-easy.jpg)

1. Put Ghost on a vocal, synth or drum loop. It opens in the **Easy** view.
2. Load a preset such as *Vocal Polish*, *Ascension* or *Prism Echo*, then stop playback and listen to what stays behind.
3. Turn **Manifest** up. One knob moves the whole sound from subtle to possessed.
4. Drag the glowing wisp in **the Room**: left and right pans the effect, up pushes it into the distance.
5. Hold one of the five special FX (**Banish**, **Possess**, **Grave Grab**, **Spirit Box** or **Rewind**). Right-click a button to latch it.
6. Press **CONJURE** for a new sound in one click. Press **MUTATE** to nudge the one you have, and **UNDO** to step back.

Switch to **Pro** when you want every control.

## The two views

![Pro view](images/guide-pro.jpg)

Switch views with **EASY / PRO** at the top of the window. Switching never changes the sound.

"""
    tail = """
## Troubleshooting

| Problem | Fix |
|---|---|
| Ghost does not appear | Rescan your plugins, and check that your DAW scans `C:\\Program Files\\Common Files\\VST3` |
| Windows blocks the installer | Choose **More info > Run anyway** |
| You hear no change | Check that the plugin is not bypassed in your DAW, that the wet or mix amount is above zero, and that no slot is left on **SOLO** or **DELTA** |
| Medium is silent | Medium needs an input to speak through; in MIDI tuning it sings once you play a note. With Voice on Key Input, route a playing track to Ghost's Key input |
| The sidechain does nothing | Check the routing for your DAW, and that the source track is playing |
| MIDI does nothing | Your DAW must send MIDI to the plugin. In FL Studio, match the MIDI input port in the plugin wrapper (cog > **Settings**) to your controller. Serato Studio does not send MIDI to effects |

**Support:** LowKei Audio, lkshot.com
"""
    return head + "\n".join(body) + tail


CSS = """
@page { size: Letter; margin: 0.8in 0.85in 0.85in 0.85in; }
@page :first { margin: 0; }
body { font-family: 'Inter', 'Segoe UI', Arial, sans-serif; color: #111; font-size: 10.5pt; line-height: 1.55; margin: 0; }
.cover { height: 11in; width: 8.5in; background: #12141c; color: #fff; position: relative; page-break-after: always; }
.cover .bar { height: 0.14in; background: ACCENT; }
.cover .brand { position: absolute; top: 0.95in; left: 0.85in; letter-spacing: 0.32em; font-size: 10pt; font-weight: 600; }
.cover .kicker { position: absolute; top: 2.0in; left: 0.85in; font-size: 13pt; color: #d6dbe3; }
.cover h1 { position: absolute; top: 2.25in; left: 0.82in; font-size: 52pt; margin: 0; border: none; color: #fff; font-weight: 700; letter-spacing: -0.02em; }
.cover .tag { position: absolute; top: 3.35in; left: 0.85in; font-size: 15pt; color: #fff; }
.cover img { position: absolute; top: 4.0in; left: 0.85in; width: 6.8in; border-radius: 6px; box-shadow: 0 6px 30px rgba(0,0,0,0.6); }
.cover .foot { position: absolute; bottom: 0.75in; left: 0.85in; right: 0.85in; font-size: 10pt; color: #d6dbe3; display: flex; justify-content: space-between; }
h1 { display: none; }
h2 { font-size: 19pt; font-weight: 700; margin: 0 0 10px; padding-bottom: 6px; border-bottom: 1.5px solid #c9cfd5; page-break-before: always; page-break-after: avoid; }
h2.first { page-break-before: avoid; }
h3 { font-size: 12.5pt; font-weight: 600; margin: 18px 0 6px; page-break-after: avoid; }
p, li { orphans: 3; widows: 3; }
code { font-family: 'DejaVu Sans Mono', Consolas, monospace; background: #eef1f3; padding: 1px 4px; border-radius: 3px; font-size: 8.8pt; }
table { border-collapse: collapse; width: 100%; margin: 10px 0 14px; font-size: 9.4pt; }
tr { page-break-inside: avoid; }
th { background: #14213d; color: #fff; text-align: left; padding: 6px 9px; font-weight: 600; }
td { border-bottom: 1px solid #d5dbe0; padding: 6px 9px; vertical-align: top; }
td:first-child { font-weight: 600; white-space: nowrap; }
table.facts th { display: none; }
img { max-width: 100%; border-radius: 4px; margin: 6px 0; }
a { color: #0b4f8a; text-decoration: none; }
.toc { columns: 2; font-size: 10pt; }
.toc ol { margin: 0; padding-left: 22px; }
""".replace("ACCENT", ACCENT)


def build_pdf(md_text: str, out_pdf: pathlib.Path) -> None:
    v = version()
    html_body = markdown.markdown(md_text, extensions=["tables", "fenced_code"])
    # The first page after the cover has no rule above it; the facts table hides its empty header.
    html_body = html_body.replace("<table>", '<table class="facts">', 1)
    titles = re.findall(r"<h2>(.*?)</h2>", html_body)
    toc = '<h3>In this guide</h3><div class="toc"><ol>' + "".join(f"<li>{t}</li>" for t in titles) + "</ol></div>"
    first_h2 = html_body.find("<h2>")
    html_body = html_body[:first_h2] + toc + html_body[first_h2:]
    html_body = html_body.replace("<h2>", "<h2>", 1)
    shot = (ROOT / "docs" / "images" / "guide-easy.jpg").as_uri()
    cover = f"""<div class="cover"><div class="bar"></div><div class="brand">LOWKEI AUDIO</div>
<div class="kicker">Haunted multi-effect</div><h1 style="display:block">Ghost</h1>
<div class="tag">Stop playing, and the sound lingers.</div><img src="{shot}">
<div class="foot"><span>User Guide</span><span>Version {v}</span></div></div>"""
    base = (ROOT / "docs").as_uri() + "/"
    html = f"""<!DOCTYPE html><html><head><meta charset="utf-8"><title>Ghost User Guide</title><base href="{base}">
<style>{CSS}</style></head><body>{cover}<div class="content">{html_body}</div></body></html>"""
    with tempfile.TemporaryDirectory() as tmp:
        page = pathlib.Path(tmp) / "guide.html"
        page.write_text(html)
        raw = pathlib.Path(tmp) / "raw.pdf"
        script = f"""
const {{ chromium }} = require('playwright');
(async () => {{
  const b = await chromium.launch({{ executablePath: '/usr/bin/google-chrome' }});
  const p = await b.newPage();
  await p.goto('{page.as_uri()}', {{ waitUntil: 'networkidle' }});
  await p.pdf({{ path: '{raw}', format: 'Letter', printBackground: true, preferCSSPageSize: true }});
  await b.close();
}})();"""
        js = pathlib.Path(tmp) / "pdf.js"
        js.write_text(script)
        subprocess.run(["node", str(js)], check=True)
        stamp_footers(raw, out_pdf)


def stamp_footers(raw: pathlib.Path, out_pdf: pathlib.Path) -> None:
    """Footer on every page but the cover: the guide's name left, the page number right."""
    import io
    from pypdf import PdfReader, PdfWriter
    from reportlab.pdfgen import canvas
    from reportlab.pdfbase import pdfmetrics
    from reportlab.pdfbase.ttfonts import TTFont
    font = "Helvetica"
    for path in ["/usr/share/fonts/truetype/inter/Inter-Regular.ttf", "/usr/share/fonts/opentype/inter/Inter-Regular.otf"]:
        if pathlib.Path(path).exists() and path.endswith(".ttf"):
            pdfmetrics.registerFont(TTFont("Inter", path)); font = "Inter"; break
    reader = PdfReader(str(raw))
    writer = PdfWriter()
    for i, page in enumerate(reader.pages):
        if i > 0:
            w, h = float(page.mediabox.width), float(page.mediabox.height)
            buf = io.BytesIO()
            c = canvas.Canvas(buf, pagesize=(w, h))
            c.setFont(font, 7.5); c.setFillColorRGB(0.27, 0.27, 0.27)
            c.drawString(0.85 * 72, 0.45 * 72, "Ghost User Guide")
            c.drawRightString(w - 0.85 * 72, 0.45 * 72, str(i + 1))
            c.save(); buf.seek(0)
            page.merge_page(PdfReader(buf).pages[0])
        writer.add_page(page)
    writer.add_metadata({"/Title": "Ghost User Guide", "/Author": "LowKei Audio"})
    with open(out_pdf, "wb") as f:
        writer.write(f)


def main() -> None:
    text = guide_md()
    OUT_MD.write_text(text)
    subprocess.run(["pandoc", str(OUT_MD), "-t", "plain", "--wrap=auto", "--columns=90", "-o",
                    str(OUT_MD.with_suffix(".txt"))], check=True)
    build_pdf(text, OUT_MD.with_suffix(".pdf"))
    print("built", OUT_MD.name, "(.md, .txt, .pdf)")


if __name__ == "__main__":
    main()
