"""Check the SDK/extended-draw boundary even on hosts without D3D9.

This is a source regression check for literal cN and the project's shared
upload paths. Dynamic registers and matrix ranges still need in-engine tests.
"""
from pathlib import Path
import re
import unittest

SHADERS = Path(__file__).resolve().parents[2] / "materialsystem/stdshaders"


def code(path):
    src = path.read_bytes().decode("utf-8", errors="replace")
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", src, flags=re.DOTALL)


def needs_extended(src):
    # c29 and c30 are owned by fog/tone mapping. c31 is the stock
    # flashlight scale. c32 and higher lie outside the SDK state cache.
    writes = re.findall(r"\bSetPixelShaderConstant\w*\(\s*(\d+)\s*[+,]", src)
    return any(int(r) >= 29 and int(r) != 31 for r in writes) or re.search(
        r'\b(DrawPassComposite|DrawPassLightPass(?:Volum)?|'
        r'CommitShadowProjectionConstants_Ortho_Composite)\s*\(|'
        r'#include\s+"fplus_shared\.h"', src
    )


class ShaderConstantContract(unittest.TestCase):
    def test_default_draw_unmodified(self):
        header = code(SHADERS / "BaseVSShader.h")
        self.assertNotRegex(header, r"#\s*(?:undef|define)\s+SHADER_DRAW\b")
        self.assertIn("!HL2RPM_EnsurePixelShaderConstants", header)

    def test_extended_passes(self):
        scanned = 0
        for path in SHADERS.glob("*.cpp"):
            blocks = re.split(r"\bBEGIN_VS_SHADER(?:_FLAGS)?\s*\(", code(path))
            for block in blocks[1:]:
                name = block.split(",", 1)[0].strip()
                if needs_extended(block) or '#include "fplus_shared.h"' in blocks[0]:
                    with self.subTest(file=path.name, shader=name):
                        self.assertRegex(block, r"\bHL2RPM_EXTENDED_DRAW\b")
                    scanned += 1
        self.assertGreaterEqual(scanned, 18)

    def test_parse_uploads(self):
        for reg in (29, 30, 32, 33, 100):
            self.assertTrue(needs_extended(f"api->SetPixelShaderConstant( {reg} + i, v );"))
        self.assertFalse(needs_extended("p->SetPixelShaderConstant( 31, vScreenScale, 1 );"))


if __name__ == "__main__":
    unittest.main()
