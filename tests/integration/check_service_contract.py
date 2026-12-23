"""Compare the shipped D-Bus signatures with the running service."""

import sys
import xml.etree.ElementTree as ET


def signatures(source):
    node = ET.parse(source).find("interface[@name='org.modernime.Service1']")
    if node is None:
        raise SystemExit("Missing org.modernime.Service1 interface")
    result = set()
    for member in node:
        if member.tag not in ("method", "signal"):
            continue
        default = "out" if member.tag == "signal" else "in"
        arguments = {"in": [], "out": []}
        for arg in member.findall("arg"):
            arguments[arg.get("direction", default)].append(arg.attrib["type"])
        result.add((member.tag, member.attrib["name"], tuple(arguments["in"]), tuple(arguments["out"])))
    return result


declared = signatures(sys.argv[1])
live = signatures(sys.stdin)
if live != declared:
    raise SystemExit(f"Only in XML: {declared - live}\nOnly on D-Bus: {live - declared}")
