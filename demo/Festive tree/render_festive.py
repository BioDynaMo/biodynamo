# ParaView visualization script for BioDynaMo's Festive Tree demo.
# Usage:
#   - Inside ParaView GUI: Tools -> Python Shell -> Run Script -> select render_festive.py
#   - Headless / CLI:      pvpython render_festive.py
#
# Renders FestiveCell as discrete-colored spheres (0: Needle, 1: Shimmer, 2: Ornament, 3: Star)
# and NeuriteElement as oriented 3D cylinders (cyan/gold garlands + amber star rays) on a dark
# scientific background—matching the BioDynaMo holiday visualization style.

import glob
import os
from paraview.simple import *

paraview.simple._DisableFirstRenderCameraReset()

def find_file(patterns):
    for pat in patterns:
        matches = sorted(glob.glob(pat, recursive=True))
        if matches:
            return matches[0]
    return None

# Locate BioDynaMo VTK/PVD outputs (works from project root or output/ subdir)
cell_file = find_file([
    "output/**/FestiveCell*.pvsm",
    "output/**/FestiveCell*.pvd",
    "output/**/FestiveCell*.vtp",
    "output/**/FestiveCell*.vtu",
    "**/FestiveCell*.pvd",
])
neurite_file = find_file([
    "output/**/NeuriteElement*.pvd",
    "output/**/NeuriteElement*.vtp",
    "output/**/NeuriteElement*.vtu",
    "**/NeuriteElement*.pvd",
])

if not cell_file:
    raise RuntimeError(
        "Could not find FestiveCell output files under ./output/. "
        "Run the simulation first or update cell_file/neurite_file paths."
    )

view = GetActiveViewOrCreate("RenderView")
view.UseColorPaletteForBackground = 0
view.Background = [0.10, 0.10, 0.11]  # Matte charcoal
view.OrientationAxesVisibility = 1

# Jump to final timestep for static snapshot (press Play in GUI to watch full dynamics)
scene = GetAnimationScene()

# ---------------------------------------------------------------------------
# 1. FestiveCell -> Sphere Glyphs with 4-class discrete Agent Type colormap
# ---------------------------------------------------------------------------
cells_src = OpenDataFile(cell_file)
cells_src.UpdatePipeline()

scene.UpdateAnimationUsingDataTimeSteps()
scene.GoToLast()

sphere_glyph = Glyph(Input=cells_src, GlyphType="Sphere")
sphere_glyph.GlyphType.ThetaResolution = 18
sphere_glyph.GlyphType.PhiResolution = 18
sphere_glyph.GlyphType.Radius = 0.5  # ScaleFactor=1.0 -> diameter_ maps directly to diameter
sphere_glyph.ScaleArray = ["POINTS", "diameter_"]
sphere_glyph.ScaleFactor = 1.0
sphere_glyph.GlyphMode = "All Points"

cell_disp = Show(sphere_glyph, view)
ColorBy(cell_disp, ("POINTS", "color_id_"))

lut = GetColorTransferFunction("color_id_")
lut.InterpretValuesAsCategories = 1
lut.Annotations = [
    "0", "0: Needle",
    "1", "1: Shimmer",
    "2", "2: Ornament",
    "3", "3: Star",
]
lut.IndexedColors = [
    0.18, 0.45, 0.28,  # 0: Pine green
    0.22, 0.72, 0.80,  # 1: Cyan shimmer
    0.78, 0.12, 0.16,  # 2: Ruby ornament
    0.92, 0.65, 0.14,  # 3: Amber gold star
]
lut.IndexedOpacities = [1.0, 1.0, 1.0, 1.0]

cell_disp.SetScalarBarVisibility(view, True)
bar = GetScalarBar(lut, view)
bar.Title = "Agent Type"
bar.ComponentTitle = ""
bar.TitleColor = [0.9, 0.9, 0.9]
bar.LabelColor = [0.85, 0.85, 0.85]
bar.WindowLocation = "Any Location"
bar.Position = [0.82, 0.30]
bar.ScalarBarLength = 0.42

# Subtle bounding box axes grid
cell_disp.DataAxesGrid.GridAxesVisibility = 1
cell_disp.DataAxesGrid.GridColor = [0.38, 0.38, 0.42]
cell_disp.DataAxesGrid.XLabelColor = [0.70, 0.70, 0.74]
cell_disp.DataAxesGrid.YLabelColor = [0.70, 0.70, 0.74]
cell_disp.DataAxesGrid.ZLabelColor = [0.70, 0.70, 0.74]
cell_disp.DataAxesGrid.XTitleColor = [0.85, 0.85, 0.88]
cell_disp.DataAxesGrid.YTitleColor = [0.85, 0.85, 0.88]
cell_disp.DataAxesGrid.ZTitleColor = [0.85, 0.85, 0.88]

# ---------------------------------------------------------------------------
# 2. NeuriteElement -> Oriented 3D Cylinder Glyphs (garlands & star spikes)
# ---------------------------------------------------------------------------
if neurite_file:
    neurites_src = OpenDataFile(neurite_file)
    neurites_src.UpdatePipeline()

    # Rotate ParaView's default Y-aligned Cylinder onto +X so Glyph orientation aligns with spring_axis_
    cyl = Cylinder()
    cyl.Resolution = 14
    cyl.Radius = 0.14
    cyl.Height = 1.0

    # BioDynaMo's built-in Cylinder glyph works directly when scaled by actual_length_
    # and oriented by spring_axis_. Use Transform to align cylinder height along X axis.
    aligned_cyl = Transform(Input=cyl)
    aligned_cyl.Transform.Rotate = [0.0, 0.0, -90.0]

    neurite_glyph = Glyph(Input=neurites_src, GlyphType=aligned_cyl)
    neurite_glyph.OrientationArray = ["POINTS", "spring_axis_"]
    neurite_glyph.ScaleArray = ["POINTS", "actual_length_"]
    neurite_glyph.ScaleFactor = 1.05
    neurite_glyph.GlyphMode = "All Points"

    n_disp = Show(neurite_glyph, view)
    ColorBy(n_disp, ("POINTS", "diameter_"))

    # Color by diameter bands:
    #   < 2.6 -> Cyan garland, 2.6..3.2 -> Pale gold garland, > 3.2 -> Amber gold star
    nlut = GetColorTransferFunction("diameter_")
    nlut.RGBPoints = [
        1.4, 0.28, 0.78, 0.88,
        2.5, 0.28, 0.78, 0.88,
        2.7, 0.92, 0.84, 0.56,
        3.2, 0.92, 0.84, 0.56,
        3.4, 0.95, 0.66, 0.12,
        4.1, 0.95, 0.66, 0.12,
    ]
    n_disp.SetScalarBarVisibility(view, False)

# Frame the tree cleanly
view.CameraPosition = [245.0, -245.0, 125.0]
view.CameraFocalPoint = [0.0, 0.0, 96.0]
view.CameraViewUp = [0.0, 0.0, 1.0]
Render()

print("Festive Tree visualization configured! Press Play to watch clustering & morphogenesis.")
