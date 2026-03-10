"""ParaView free animation template (pvpython).

Usage (example):
  pvpython paraview_animation_template.py --input results/case.foam --out flow_animation.mp4

Requires free/open-source ParaView.
"""

from __future__ import annotations

import argparse


def main() -> None:
    parser = argparse.ArgumentParser(description="Generate a ParaView flow animation from CFD results.")
    parser.add_argument("--input", required=True, help="Path to OpenFOAM .foam or VTK result file")
    parser.add_argument("--out", required=True, help="Output animation path, e.g. flow_animation.mp4")
    parser.add_argument("--field", default="U", help="Field to color by (default: U)")
    parser.add_argument("--fps", type=int, default=24, help="Frames per second")
    parser.add_argument("--width", type=int, default=1920)
    parser.add_argument("--height", type=int, default=1080)
    args = parser.parse_args()

    from paraview.simple import (  # type: ignore
        ColorBy,
        CreateLayout,
        CreateView,
        GetAnimationScene,
        GetColorTransferFunction,
        OpenDataFile,
        Render,
        SaveAnimation,
        Show,
    )

    source = OpenDataFile(args.input)
    view = CreateView("RenderView")
    layout = CreateLayout("QFDAnimationLayout")
    layout.AssignView(0, view)

    display = Show(source, view)
    ColorBy(display, ("POINTS", args.field))
    lut = GetColorTransferFunction(args.field)
    display.SetScalarBarVisibility(view, True)

    scene = GetAnimationScene()
    scene.UpdateAnimationUsingDataTimeSteps()

    Render(view)
    SaveAnimation(
        args.out,
        view,
        FrameRate=args.fps,
        ImageResolution=[args.width, args.height],
        Compression=True,
    )

    print(f"Saved animation: {args.out}")
    print(f"Color field: {args.field}")
    print(f"LUT name: {lut.GetXMLLabel() if hasattr(lut, 'GetXMLLabel') else args.field}")


if __name__ == "__main__":
    main()
