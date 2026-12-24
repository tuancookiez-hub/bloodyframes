"""Writes web/* into web/page.blood and kit/* into scene/kit_text.blood so the program carries them. Run after changing one: python tools/embed.py"""
import pathlib

root = pathlib.Path(__file__).resolve().parent.parent

page = "/// Generated from web/ by tools/embed.py.\nnamespace bloodyframes\n"
for name, file in (("PAGE_HTML", "index.html"), ("PAGE_CSS", "style.css"), ("PAGE_JS", "app.js")):
    text = (root / "web" / file).read_text(encoding="utf-8")
    assert '"#' not in text, f'{file} must not contain "#, which ends the text in Blood'
    page += f'\npriv const {name}: str = r#"{text}"#\n'
(root / "web" / "page.blood").write_text(page, encoding="utf-8", newline="\n")

parts = []
for file in sorted((root / "kit").glob("*.blood")):
    if file.is_file() and not file.stem.endswith("_tests"):
        text = file.read_text(encoding="utf-8")
        assert '"#' not in text, f'kit/{file.name} must not contain "#, which ends the text in Blood'
        parts.append(f'        ("bf_kit_{file.name}", r#"{text}"#),\n')
kit = "/// Generated from kit/ by tools/embed.py: the files a scene in Blood is compiled with.\nnamespace bloodyframes\n\npriv fn kit_files() -> Vec<(str, str)> {\n    [\n" + "".join(parts) + "    ]\n}\n"
(root / "scene" / "kit_text.blood").write_text(kit, encoding="utf-8", newline="\n")
