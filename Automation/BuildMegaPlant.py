#============================================================================================================================================
#                                                            BUILDMEGAPLANT.PY
#============================================================================================================================================
# 🧩 Embed the local factory geometry, navigation, Three.js dependencies and licensed fonts into one portable HTML file.

import argparse
import base64
import json
from pathlib import Path
import re

RepositoryRoot = Path(__file__).resolve().parents[1]
PlantRoot = RepositoryRoot / "Experimental" / "MegaPlant"
VendorRoot = RepositoryRoot / "Experimental" / "ParticleEditor" / "Vendor"
PagePath = RepositoryRoot / "MegaPlant.html"
StyleBeginning = "<!-- MegaPlantStyles:Start -->"
StyleEnding = "<!-- MegaPlantStyles:End -->"
ExecutionBeginning = "<!-- MegaPlantExecution:Start -->"
ExecutionEnding = "<!-- MegaPlantExecution:End -->"

ThreeLicense = """Three.js / OrbitControls
Copyright 2010-2026 Three.js Authors
SPDX-License-Identifier: MIT

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
"""


def EncodeModule(Source):
    return "data:text/javascript;base64," + base64.b64encode(Source.encode("utf-8")).decode("ascii")


def EmbedFont(Match):
    FontPath = (PlantRoot / Match.group(1)).resolve()
    FontPath.relative_to(RepositoryRoot)
    Mime = "font/woff2" if FontPath.suffix == ".woff2" else "font/ttf"
    Encoded = base64.b64encode(FontPath.read_bytes()).decode("ascii")
    return f"url('data:{Mime};base64,{Encoded}')"


def ReplaceSection(Page, Beginning, Ending, Replacement, Original):
    if Beginning not in Page:
        if Page.count(Original) != 1:
            raise ValueError(f"Expected exactly one insertion location: {Original}")
        return Page.replace(Original, f"{Beginning}\n{Replacement}\n    {Ending}")
    Pattern = re.escape(Beginning) + r".*?" + re.escape(Ending)
    Result, Count = re.subn(Pattern, lambda Match: f"{Beginning}\n{Replacement}\n    {Ending}", Page, flags=re.S)
    if Count != 1:
        raise ValueError(f"Expected exactly one generated section: {Beginning}")
    return Result


def ConstructPage():
    Page = PagePath.read_text(encoding="utf-8")
    Appearance = (PlantRoot / "MegaPlant.css").read_text(encoding="utf-8")
    Appearance = re.sub(r"url\(['\"]?(\.\./[^)'\"]+)['\"]?\)", EmbedFont, Appearance)
    Modules = {
        "PlantThree": (VendorRoot / "three.esm.min.js").read_text(encoding="utf-8"),
        "PlantOrbitControls": (VendorRoot / "orbit-controls.esm.min.js").read_text(encoding="utf-8"),
        "PlantGeometry": (PlantRoot / "PlantGeometry.js").read_text(encoding="utf-8"),
        "PlantOptics": (PlantRoot / "PlantOptics.js").read_text(encoding="utf-8"),
        "PlantNavigation": (PlantRoot / "MegaPlant.js").read_text(encoding="utf-8"),
    }
    Modules["PlantOrbitControls"] = Modules["PlantOrbitControls"].replace('"./three.esm.min.js"', '"PlantThree"')
    for Token in ["PlantGeometry", "PlantOptics", "PlantNavigation"]:
        Source = Modules[Token]
        Source = Source.replace("'../ParticleEditor/Vendor/three.esm.min.js'", "'PlantThree'")
        Source = Source.replace("'../ParticleEditor/Vendor/orbit-controls.esm.min.js'", "'PlantOrbitControls'")
        Source = Source.replace("'./PlantGeometry.js'", "'PlantGeometry'")
        Source = Source.replace("'./PlantOptics.js'", "'PlantOptics'")
        Modules[Token] = Source
    Imports = json.dumps({"imports": {Token: EncodeModule(Source) for Token, Source in Modules.items()}}, separators=(",", ":"))
    Licenses = ThreeLicense + "\n\n" + (RepositoryRoot / "Workbench/Fonts/DMSans-OFL.txt").read_text(encoding="utf-8")
    Licenses += "\n\n" + (RepositoryRoot / "Workbench/Fonts/ChakraPetch-OFL.txt").read_text(encoding="utf-8")
    Execution = (
        '    <script type="importmap">' + Imports + '</script>\n'
        '    <script type="module">import \'PlantNavigation\';</script>\n'
        '    <script type="text/plain" id="ThirdPartyLicenses">\n' + Licenses + '</script>'
    )
    Page = ReplaceSection(Page, StyleBeginning, StyleEnding, "    <style>\n" + Appearance + "    </style>",
                          '<link rel="stylesheet" href="Experimental/MegaPlant/MegaPlant.css">')
    Page = ReplaceSection(Page, ExecutionBeginning, ExecutionEnding, Execution,
                          '<script type="module" src="Experimental/MegaPlant/MegaPlant.js"></script>')
    return Page


def BuildMegaPlant():
    Arguments = argparse.ArgumentParser(description="Rebuild the standalone FERRO facility HTML from local source.")
    Arguments.add_argument("--check", action="store_true", help="Verify the HTML matches its source without writing it.")
    Parameters = Arguments.parse_args()
    Page = ConstructPage()
    if Parameters.check:
        if PagePath.read_text(encoding="utf-8") != Page:
            raise SystemExit("MegaPlant.html is out of date. Run python3 Automation/BuildMegaPlant.py.")
        print("MegaPlant.html matches its local source, libraries and embedded fonts.")
    else:
        PagePath.write_text(Page, encoding="utf-8")
        print(f"Built {PagePath.name}: {len(Page.encode('utf-8')):,} bytes; no runtime network dependencies.")


if __name__ == "__main__":
    BuildMegaPlant()
