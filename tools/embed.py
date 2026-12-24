"""Writes runtime/*.js into runtime_js.h, web/* into web_page.blood and kit/* into kit_text.blood so the program carries them. Run after changing one: python tools/embed.py

jsx.js is the JSX translator, core.js is `import ... from 'bloodyframes'`, and any other NAME.js is 'bloodyframes/NAME'.
"""
import pathlib

root = pathlib.Path(__file__).resolve().parent.parent
names = sorted(p.stem for p in (root / "runtime").glob("*.js"))
out = "// Generated from runtime/*.js by tools/embed.py.\n"
for name in names:
    data = (root / "runtime" / f"{name}.js").read_bytes().replace(b"\r\n", b"\n") + b"\0"
    rows = [", ".join(map(str, data[i:i + 32])) for i in range(0, len(data), 32)]
    out += f"static const char bf_{name}_js[] = {{\n" + ",\n".join(rows) + "\n};\n"
rows = "".join(f'    {{"bloodyframes{"" if n == "core" else "/" + n}", bf_{n}_js, sizeof bf_{n}_js - 1}},\n' for n in names if n != "jsx")
out += "static const struct { const char *name, *src; size_t len; } bf_modules[] = {\n" + rows + "};\n"
(root / "runtime_js.h").write_text(out, newline="\n")

page = "/// Generated from web/ by tools/embed.py.\nnamespace bloodyframes\n"
for name, file in (("PAGE_HTML", "index.html"), ("PAGE_CSS", "style.css"), ("PAGE_JS", "app.js")):
    text = (root / "web" / file).read_text(encoding="utf-8")
    assert '"#' not in text, f'{file} must not contain "#, which ends the text in Blood'
    page += f'\npriv const {name}: str = r#"{text}"#\n'
(root / "web_page.blood").write_text(page, encoding="utf-8", newline="\n")

parts = []
for file in sorted([*(root / "kit").glob("*.blood"), *(root / "kit").glob("*.c")]):
    text = file.read_text(encoding="utf-8")
    if not file.stem.endswith("_tests"):
        assert '"#' not in text, f'kit/{file.name} must not contain "#, which ends the text in Blood'
        parts.append(f'        ("bf_kit_{file.name}", r#"{text}"#),\n')
kit = "/// Generated from kit/ by tools/embed.py: the files a scene in Blood is compiled with.\nnamespace bloodyframes\n\npriv fn kit_files() -> Vec<(str, str)> {\n    [\n" + "".join(parts) + "    ]\n}\n"
(root / "kit_text.blood").write_text(kit, encoding="utf-8", newline="\n")
