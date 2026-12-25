"""Writes web/*, kit/* and shader/soft_kit.h into Blood files, so that the program carries them. Run after changing one: python tools/embed.py"""
import pathlib

root = pathlib.Path(__file__).resolve().parent.parent

page = "/// Generated from web/ by tools/embed.py.\nnamespace bloodyframes\n"
scripts = sorted((root / "web").glob("*.js"))
names = {"index.html": "PAGE_HTML", "style.css": "PAGE_CSS", **{f.name: f"PAGE_{f.stem.upper()}_JS" for f in scripts}}
for file, name in names.items():
    text = (root / "web" / file).read_text(encoding="utf-8")
    assert '"#' not in text, f'{file} must not contain "#, which ends the text in Blood'
    page += f'\npriv const {name}: str = r#"{text}"#\n'
page += "\n/// The script of the page at `path`, or nothing.\npriv fn page_script(path: str) -> str {\n    match path {\n"
page += "".join(f'        "/{f.name}" => {names[f.name]}.clone()\n' for f in scripts) + '        _ => ""\n    }\n}\n'
(root / "web" / "page.blood").write_text(page, encoding="utf-8", newline="\n")

parts = []
for file in sorted((root / "kit").glob("*.blood")):
    if file.is_file() and not file.stem.endswith("_tests"):
        text = file.read_text(encoding="utf-8")
        assert '"#' not in text, f'kit/{file.name} must not contain "#, which ends the text in Blood'
        parts.append(f'        ("bf_kit_{file.name}", r#"{text}"#),\n')
kit = "/// Generated from kit/ by tools/embed.py: the files a scene in Blood is compiled with.\nnamespace bloodyframes\n\npriv fn kit_files() -> Vec<(str, str)> {\n    [\n" + "".join(parts) + "    ]\n}\n"
(root / "scene" / "kit_text.blood").write_text(kit, encoding="utf-8", newline="\n")

text = (root / "shader" / "soft_kit.h").read_text(encoding="utf-8")
assert '"#' not in text, 'shader/soft_kit.h must not contain "#, which ends the text in Blood'
soft = f'/// Generated from shader/soft_kit.h by tools/embed.py: what the C of a shader stands on.\nnamespace bloodyframes\n\npriv const GLSL_KIT: str = r#"{text}"#\n'
(root / "shader" / "soft_text.blood").write_text(soft, encoding="utf-8", newline="\n")
