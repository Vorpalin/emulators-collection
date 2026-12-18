"""Regression tests for the Doxygen Wiki generator."""
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import generate_wiki


class WikiGeneratorTests(unittest.TestCase):
    def test_nested_markup_and_paragraphs(self):
        node = ET.fromstring("<detaileddescription><para>First <bold>bold</bold> <computeroutput>x</computeroutput>.</para><para>Second <emphasis>italic</emphasis>.</para></detaileddescription>")
        result = generate_wiki.clean_text(node)
        self.assertIn("**bold**", result)
        self.assertIn("`x`", result)
        self.assertIn("*italic*", result)
        self.assertIn("\n\n", result)

    def test_lists_and_links(self):
        node = ET.fromstring('<detaileddescription><para><ulink url="https://example.com">docs</ulink></para><itemizedlist><listitem><para>One</para></listitem><listitem><para>Two</para></listitem></itemizedlist></detaileddescription>')
        result = generate_wiki.clean_text(node)
        self.assertIn("[docs](https://example.com)", result)
        self.assertIn("- One", result)
        self.assertIn("- Two", result)


    def test_programlisting_preserves_code_lines_and_spaces(self):
        node = ET.fromstring("<programlisting><codeline><highlight class='normal'>int</highlight><sp/><highlight class='normal'>value;</highlight></codeline><codeline><highlight class='normal'>return</highlight><sp/><highlight class='normal'>0;</highlight></codeline></programlisting>")
        result = generate_wiki.clean_text(node)
        self.assertIn("int value;\\nreturn 0;", result)

    def test_table_escape(self):
        self.assertEqual(generate_wiki._escape_table("a|b\nc"), "a\\|b<br>c")

    def test_filename_collision(self):
        used = set()
        self.assertNotEqual(generate_wiki._safe_filename("A::B_C", used), generate_wiki._safe_filename("A_B::C", used))

    def test_invalid_xml_preserves_existing_output(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            xml = root / "xml"
            output = root / "api"
            xml.mkdir()
            output.mkdir()
            sentinel = output / "old.md"
            sentinel.write_text("keep", encoding="utf-8")
            (xml / "bad.xml").write_text("<doxygen><compounddef>", encoding="utf-8")
            with self.assertRaises(RuntimeError):
                generate_wiki.generate(xml, output)
            self.assertEqual(sentinel.read_text(encoding="utf-8"), "keep")

    def test_no_class_fails(self):
        with tempfile.TemporaryDirectory() as tmp:
            xml = Path(tmp) / "xml"
            xml.mkdir()
            (xml / "index.xml").write_text("<doxygenindex/>", encoding="utf-8")
            with self.assertRaisesRegex(RuntimeError, "no documented classes"):
                generate_wiki.generate(xml, Path(tmp) / "api")

    def test_parameter_table_escapes_pipe(self):
        compound = ET.fromstring('<compounddef kind="class"><compoundname>Sample</compoundname><sectiondef><memberdef kind="function"><name>run</name><argsstring>(int value)</argsstring><type>void</type><detaileddescription><parameterlist kind="param"><parameteritem><parameternamelist><parametername>value</parametername></parameternamelist><parameterdescription><para>left | right</para></parameterdescription></parameteritem></parameterlist></detaileddescription></memberdef></sectiondef></compounddef>')
        with tempfile.TemporaryDirectory() as tmp:
            page = generate_wiki.write_compound(compound, Path(tmp), set())
            self.assertIn("left \\| right", page.read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
