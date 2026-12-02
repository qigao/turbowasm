"""Embed the example's compiled WebAssembly bytes in an offline HTML page."""

from base64 import b64encode
from html import escape
from pathlib import Path
from string import Template
import sys
from tempfile import TemporaryDirectory
from textwrap import indent


if __name__ == "__main__":
    title, caller, wasm, output = sys.argv[1:]
    caller_path, wasm_path, output_path = map(Path, (caller, wasm, output))
    template_path = Path(__file__).with_name("index.html.in")
    template = Template(template_path.read_text(encoding="utf-8"))
    content = template.substitute(
        title=escape(title),
        caller=indent(caller_path.read_text(encoding="utf-8").rstrip(), "    "),
        wasm_base64=b64encode(wasm_path.read_bytes()).decode("ascii"),
    )
    with TemporaryDirectory(dir=output_path.parent) as temporary:
        page = Path(temporary) / output_path.name
        page.write_text(content, encoding="utf-8")
        page.replace(output_path)
