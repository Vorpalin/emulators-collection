#!/usr/bin/env python3
"""Generate GitHub Wiki Markdown pages from Doxygen XML."""
from __future__ import annotations
import hashlib
import html
import re
import shutil
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

XML_DIR = Path("build/doxygen/xml")
OUTPUT_DIR = Path("build/wiki/api")


def _children(node: ET.Element) -> str:
    out = node.text or ""
    for child in node:
        out += render_node(child)
        out += child.tail or ""
    return out


def render_node(node: ET.Element) -> str:
    """Render Doxygen mixed-content XML while retaining inline and block markup."""
    tag, body = node.tag, _children(node)
    if tag in {"briefdescription", "detaileddescription", "para"}:
        return body.strip() + "\n\n"
    if tag == "computeroutput":
        return f"`{body.strip()}`"
    if tag == "bold":
        return f"**{body.strip()}**"
    if tag == "emphasis":
        return f"*{body.strip()}*"
    if tag == "sp":
        return " "
    if tag in {"linebreak", "hruler"}:
        return "\n"
    if tag == "ulink":
        url = node.get("url", "")
        return f"[{body.strip()}]({url})" if url else body
    if tag == "ref":
        label = body.strip() or node.get("refid", "")
        return f"[{label}](#{_anchor(label)})"
    if tag in {"itemizedlist", "orderedlist"}:
        rows = []
        for i, item in enumerate(node.findall("listitem"), 1):
            rows.append(f"{i}." if tag == "orderedlist" else "-")
            rows[-1] += " " + _children(item).strip()
        return "\n".join(rows) + "\n\n"
    if tag == "programlisting":
        # Doxygen represents source as codeline/highlight/sp nodes; itertext()
        # drops semantic space nodes and does not separate code lines.
        code = "".join(render_node(line) for line in node.findall("codeline")).rstrip()
        if not code:
            code = "".join(node.itertext()).rstrip()
        return f"\n\x60\x60\x60cpp\n{code}\n\x60\x60\x60\n\n"
    if tag == "codeline":
        return body.rstrip() + "\n"
    if tag == "highlight":
        return body
    if tag == "verbatim":
        return f"\n\x60\x60\x60\n{body.strip()}\n\x60\x60\x60\n\n"
    if tag == "simplesect":
        heading = {"return":"Returns", "see":"See also", "note":"Note",
                   "warning":"Warning", "since":"Since",
                   "deprecated":"Deprecated"}.get(node.get("kind", ""))
        return f"**{heading}:** {body.strip()}\n\n" if heading else body
    if tag == "parameterlist":
        return body
    if tag == "parameteritem":
        names = [x.text or "" for x in node.findall(".//parametername")]
        desc = node.find("parameterdescription")
        detail = clean_text(desc)
        return f"- **{', '.join(names)}**: {detail}\n"
    if tag == "formula":
        return f"${body.strip()}$"
    if tag == "mdash":
        return "—"
    if tag == "ndash":
        return "–"
    return body


def clean_text(node: ET.Element | None) -> str:
    if node is None:
        return ""
    return re.sub(r"\n{3,}", "\n\n", html.unescape(render_node(node))).strip()


def element_text(node: ET.Element | None) -> str:
    return " ".join("".join(node.itertext()).split()) if node is not None else ""


def description(node: ET.Element) -> tuple[str, str]:
    return clean_text(node.find("briefdescription")), clean_text(node.find("detaileddescription"))


def member_name(node: ET.Element) -> str:
    return element_text(node.find("name")) or node.get("name", "")


def member_type(node: ET.Element) -> str:
    return element_text(node.find("type"))


def member_signature(node: ET.Element) -> str:
    name = member_name(node)
    if not name:
        definition = element_text(node.find("definition"))
        name = definition.split("::")[-1] if definition else ""
    if not name:
        return ""
    args = element_text(node.find("argsstring"))
    if args:
        return re.sub(r"\s+(override|final)\b", "", name + args)
    params = []
    for param in node.findall("param"):
        parts = [element_text(param.find("type")), element_text(param.find("declname"))]
        params.append(" ".join(x for x in parts if x))
    return f"{name}({', '.join(params)})"


def _escape_table(value: str) -> str:
    return value.replace("\\", "\\\\").replace("|", "\\|").replace("\r", " ").replace("\n", "<br>")


def _anchor(value: str) -> str:
    return re.sub(r"[^a-z0-9-]", "", re.sub(r"\s+", "-", value.lower()))


def _safe_filename(name: str, used: set[str]) -> str:
    base = re.sub(r"[^A-Za-z0-9_.-]+", "_", name.replace("::", "_")).strip("._") or "unnamed"
    candidate = base + ".md"
    if candidate.casefold() in used:
        candidate = f"{base}-{hashlib.sha256(name.encode()).hexdigest()[:10]}.md"
    if candidate.casefold() in used:
        raise ValueError(f"Filename collision for {name!r}")
    used.add(candidate.casefold())
    return candidate


def _append_description(lines: list[str], node: ET.Element) -> None:
    brief, detail = description(node)
    if brief:
        lines.extend([brief, ""])
    if detail and detail != brief:
        lines.extend([detail, ""])


def write_compound(compound: ET.Element, output_dir: Path, used: set[str]) -> Path | None:
    kind = compound.get("kind")
    if kind not in {"class", "struct"}:
        return None
    name = element_text(compound.find("compoundname"))
    if not name:
        return None
    output = output_dir / _safe_filename(name, used)
    lines = [f"# `{name}`", "", f"**Type:** {kind}", ""]
    _append_description(lines, compound)

    bases = [element_text(x) for x in compound.findall("basecompoundref")]
    bases = [x for x in bases if x]
    if bases:
        lines.extend(["## Inheritance", ""] + [f"- `{x}`" for x in bases] + [""])

    groups = {"function": [], "variable": [], "enum": [], "typedef": []}
    for section in compound.findall("sectiondef"):
        for member in section.findall("memberdef"):
            if member.get("kind") in groups:
                groups[member.get("kind")].append(member)

    if groups["function"]:
        lines.extend(["## Functions", ""])
    for fn in groups["function"]:
        signature = member_signature(fn)
        if not signature:
            continue
        lines.extend([f"### `{signature}`", ""])
        rtype = member_type(fn)
        if rtype:
            lines.extend([f"**Return type:** `{rtype}`", ""])
        _append_description(lines, fn)
        params = []
        detail = fn.find("detaileddescription")
        if detail is not None:
            for item in detail.findall(".//parameterlist[@kind='param']/parameteritem"):
                names = [element_text(x) for x in item.findall("parameternamelist/parametername")]
                desc = clean_text(item.find("parameterdescription"))
                params.extend((n, desc) for n in names if n)
        if params:
            lines.extend(["#### Parameters", "", "| Name | Description |", "|---|---|"])
            lines.extend(f"| `{_escape_table(n)}` | {_escape_table(d)} |" for n, d in params)
            lines.append("")
        location = fn.find("location")
        if location is not None and location.get("file"):
            lines.extend([f"**Source:** `{location.get('file')}`", ""])

    for key, heading in (("variable", "Variables"), ("enum", "Enumerations"), ("typedef", "Type definitions")):
        if not groups[key]:
            continue
        lines.extend([f"## {heading}", ""])
        for member in groups[key]:
            mname = member_name(member) or ("anonymous" if key == "enum" else "unknown")
            mtype = member_type(member)
            label = f"{mtype} {mname}".strip() if key in {"variable", "typedef"} else mname
            lines.extend([f"### `{label}`", ""])
            _append_description(lines, member)
            if key == "enum":
                for value in member.findall("enumvalue"):
                    vname = element_text(value.find("name")) or value.get("name", "")
                    if vname:
                        brief, detail = description(value)
                        desc = brief or detail
                        lines.append(f"- `{vname}`: {desc}" if desc else f"- `{vname}`")
                lines.append("")
    lines.extend(["---", "", "*Automatically generated from Doxygen XML.*", ""])
    output.write_text("\n".join(lines), encoding="utf-8")
    return output


def generate(xml_dir: Path = XML_DIR, output_dir: Path = OUTPUT_DIR) -> list[Path]:
    """Validate all XML, render into a temporary directory, then atomically replace output."""
    if not xml_dir.is_dir():
        raise FileNotFoundError(f"Doxygen XML directory does not exist: {xml_dir}")
    xml_files = sorted(xml_dir.glob("*.xml"))
    if not xml_files:
        raise RuntimeError(f"No Doxygen XML files found in {xml_dir}")
    compounds = []
    for path in xml_files:
        try:
            compounds.extend(ET.parse(path).getroot().findall("compounddef"))
        except (ET.ParseError, OSError) as exc:
            raise RuntimeError(f"Cannot parse Doxygen XML file {path}: {exc}") from exc

    temporary = output_dir.with_name(output_dir.name + ".tmp")
    if temporary.exists():
        shutil.rmtree(temporary)
    temporary.mkdir(parents=True)
    generated = []
    used: set[str] = set()
    try:
        for compound in compounds:
            page = write_compound(compound, temporary, used)
            if page is not None:
                generated.append(page)
        if not generated:
            raise RuntimeError("Doxygen XML contained no documented classes or structures")
        index = ["# API Reference", "",
                 "Automatically generated from the C++ source code using Doxygen.", "",
                 "## Classes and structures", ""]
        index.extend(f"- [`{p.stem}`]({p.name})" for p in sorted(generated, key=lambda x: x.name.casefold()))
        index.append("")
        (temporary / "API.md").write_text("\n".join(index), encoding="utf-8")
        backup = output_dir.with_name(output_dir.name + ".bak")
        if backup.exists():
            shutil.rmtree(backup)
        if output_dir.exists():
            output_dir.replace(backup)
        try:
            temporary.replace(output_dir)
        except Exception:
            if backup.exists():
                backup.replace(output_dir)
            raise
        else:
            if backup.exists():
                shutil.rmtree(backup)
    except Exception:
        if temporary.exists():
            shutil.rmtree(temporary)
        raise
    return [output_dir / p.name for p in generated]


def main() -> int:
    try:
        pages = generate()
    except (FileNotFoundError, RuntimeError, OSError, ValueError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1
    print(f"Generated {len(pages)} C++ API pages.")
    for page in sorted(pages):
        print(f"  {page}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
