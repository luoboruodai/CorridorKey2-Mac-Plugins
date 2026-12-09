"""Extract only the licensed graph helpers from the pinned Nuke reference at build time."""
import argparse
import hashlib
import textwrap
from pathlib import Path


PIN = "6bb58b1e7b603aae254d65ca5633fed2abf91850"
SOURCE = "a610e72027753eec1d4c9c3849b480b69322d94b79459a54ecc23c3453dd9460"
LICENCE = "c92ce56f64162b231c7ce08ce3ed7d8cae15f01a560ca05a8e8db67878eb0065"


def checked(path, digest):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f"Unexpected {path}; use CorridorKey2.0-Nuke at {PIN}")
    return data


def prepare(checkout, dest):
    source = checked(checkout / "CorridorKey/corridorkey_nuke.py", SOURCE).decode("utf-8").splitlines(True)
    licence = checked(checkout / "LICENSE", LICENCE)

    def lines(first, last):
        return "".join(source[first - 1:last])

    def body(first, last):
        return textwrap.indent(textwrap.dedent(lines(first, last)), "    ")

    # These spans refer to the hash-checked source, not a moving upstream branch.
    graph = f'''"""Nuke graph excerpts adapted from gireshahid33/CorridorKey2.0-Nuke
https://github.com/gireshahid33/CorridorKey2.0-Nuke/tree/{PIN}
CorridorKey 2.0 by Corridor Digital / Zachary Harris. Corridor Key Licence v2
(CC BY-NC-SA with additional terms); see CorridorKey-Nuke-LICENSE.txt.
Adaptation: graph construction only; no original launcher or cache management.
"""
import re
import nuke

''' + lines(123, 125) + lines(129, 129) + "\n" + lines(288, 294) + "\n\n" + lines(520, 546) + "\n\n" + lines(641, 643)
    graph += "\n\ndef cache_graph():\n" + body(407, 455) + "    return plate, wp, wh\n"
    # No persistent Write destination: only the adapter can supply a fresh generation.
    for kind in ("plate", "hint"):
        graph = graph.replace(f'"[value parent.cache_dir]/{kind}/{kind}.%06d.exr"', '""')
    graph += "\n\ndef output_switch(plate, key):\n" + body(488, 496) + "    return sw_out\n"
    compile(graph, "ck2_shot_graph.py", "exec")
    (dest / "ck2_shot_graph.py").write_text(graph, encoding="utf-8")
    (dest / "CorridorKey-Nuke-LICENSE.txt").write_bytes(licence)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("checkout", type=Path)
    parser.add_argument("stage", type=Path)
    args = parser.parse_args()
    prepare(args.checkout, args.stage)
