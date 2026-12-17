#!/usr/bin/env python3
"""Rebuilds nitmod_menu_editor.html from editor_template.html and the menus in pak/ui.
Usage: python3 tools/menu-editor/make_editor.py /path/to/Anton-Regular.ttf
Run it again whenever pak/ui/main.menu or pak/ui/ingame_main.menu change."""
import base64, json, os, sys
here = os.path.dirname(os.path.abspath(__file__))
root = os.path.abspath(os.path.join(here, "..", ".."))
anton = sys.argv[1] if len(sys.argv) > 1 else "Anton-Regular.ttf"
main = open(os.path.join(root, "pak/ui/main.menu"), encoding="latin-1").read()
ing = open(os.path.join(root, "pak/ui/ingame_main.menu"), encoding="latin-1").read()
main_head = main[:main.index("// Liste //")]
ing_head = ing[:ing.index('\tBUTTONIMG( "disc"')]
old = [l for l in ing_head.splitlines() if l.startswith("#define WINDOW_HEIGHT")][0]
ing_head = ing_head.replace(old, "#define WINDOW_HEIGHT\t{{HEIGHT}}")
font = base64.b64encode(open(anton, "rb").read()).decode()
html = open(os.path.join(here, "editor_template.html"), encoding="utf-8").read()
html = (html.replace("/*MAIN_HEAD*/", json.dumps(main_head))
            .replace("/*ING_HEAD*/", json.dumps(ing_head))
            .replace("/*ANTON_B64*/", json.dumps(font)))
open(os.path.join(here, "nitmod_menu_editor.html"), "w", encoding="utf-8").write(html)
print("written", len(html), "bytes")
