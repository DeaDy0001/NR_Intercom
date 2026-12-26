#!/usr/bin/env python3
"""Bilder des Gehäuses aus den STL-Dateien von gehaeuse.py (Ordner out/). Braucht: pip install cadquery (bringt VTK mit).
Aufruf: python bilder.py [out-Ordner] [bilder-Ordner] [Name ...]"""
import os, sys
import vtk

HERE = os.path.dirname(os.path.abspath(__file__))
args = sys.argv[1:]
OUT = args[0] if args else os.path.join(HERE, "out")
IMG = args[1] if len(args) > 1 else os.path.join(HERE, "bilder")
ONLY = args[2:]
SCREEN = os.path.join(HERE, "../../docs/img/display-28b-oberflaeche.png")
DARK, KEY, METAL = (0.075, 0.085, 0.10), (0.86, 0.95, 0.97), (0.36, 0.38, 0.41)
COL = {"rueckschale": DARK, "frontschale": DARK, "clip": (0.05, 0.055, 0.065), "tasten": KEY, "s1_kappe": (0.8, 0.82, 0.85), "logo_einlage": (0.95, 0.95, 0.95),
       "drehknopf_links": METAL, "drehknopf_rechts": METAL, "platine_pcb": (0.02, 0.2, 0.1), "platine_glas": (0.003, 0.003, 0.005),
       "platine_akku": (0.05, 0.2, 0.5), "platine_pogo": (0.6, 0.42, 0.08), "platine_usb": (0.5, 0.5, 0.5),
       "antennenklemme": (0.85, 0.30, 0.03), "tastenhalter": (0.85, 0.30, 0.03), "platine_antenne": (0.02, 0.02, 0.022), "platine_sma": (0.75, 0.50, 0.10), "platine_kabel": (0.01, 0.01, 0.01)}
CASE = ["rueckschale", "frontschale", "clip", "tasten", "tastenhalter", "s1_kappe", "logo_einlage", "drehknopf_links", "drehknopf_rechts", "antennenklemme"]
BOARD = [f[1:-4] for f in sorted(os.listdir(OUT)) if f.startswith("_platine_")]
HELL = {"rueckschale": (0.45, 0.48, 0.52), "frontschale": (0.45, 0.48, 0.52)}
GLASS = (2.95, 55.85, 48.48, 119.78, 13.72)


def sky():
    """Einfaches Studio als Umgebung für Spiegelungen: helle Decke, zwei Softboxen."""
    import numpy as np
    from vtk.util.numpy_support import numpy_to_vtk
    h, w = 128, 256
    v = np.linspace(0, 1, h)[:, None]; u = np.linspace(0, 1, w)[None, :]
    a = 0.03 + 0.22 * v ** 2 + 2.6 * np.exp(-((u - .2) / .06) ** 2 - ((v - .7) / .13) ** 2) + 1.8 * np.exp(-((u - .72) / .09) ** 2 - ((v - .62) / .12) ** 2)
    d = np.repeat(a[:, :, None], 3, 2).astype("float32").reshape(-1, 3)
    im = vtk.vtkImageData(); im.SetDimensions(w, h, 1); im.GetPointData().SetScalars(numpy_to_vtk(d, deep=True))
    t = vtk.vtkTexture(); t.SetInputData(im); t.SetColorModeToDirectScalars(); t.MipmapOn(); t.InterpolateOn()
    return t


def scene(name, parts, eye, focus=(29.5, 60, -10), up=(0, 1, 0), dist=300, offs=None, cols=None, size=(1500, 1200), angle=30):
    if ONLY and name not in ONLY:
        return
    ren = vtk.vtkRenderer(); ren.SetBackground(0.80, 0.82, 0.85); ren.SetBackground2(0.95, 0.96, 0.97); ren.GradientBackgroundOn()
    ren.UseImageBasedLightingOn(); ren.SetEnvironmentTexture(sky(), False)
    ren.SetEnvironmentUp(0, 0.35, 0.94); ren.SetEnvironmentRight(1, 0, 0)
    for pos, i in (((-150, 220, 320), 1.5), ((260, 60, 200), 0.8), ((30, -250, 60), 0.6), ((-60, 60, -300), 0.9)):
        l = vtk.vtkLight(); l.SetPosition(*pos); l.SetFocalPoint(30, 60, 0); l.SetIntensity(i); ren.AddLight(l)
    for p in parts:
        r = vtk.vtkSTLReader(); r.SetFileName(os.path.join(OUT, "_" + p + ".stl"))
        n = vtk.vtkPolyDataNormals(); n.SetInputConnection(r.GetOutputPort()); n.SetFeatureAngle(28); n.SplittingOn()
        m = vtk.vtkPolyDataMapper(); m.SetInputConnection(n.GetOutputPort()); m.ScalarVisibilityOff()
        a = vtk.vtkActor(); a.SetMapper(m); q = a.GetProperty(); q.SetInterpolationToPBR()
        q.SetColor(*(cols or {}).get(p, COL.get(p, (0.12, 0.12, 0.13))))
        q.SetMetallic(0.85 if "drehknopf" in p else 0.0)
        q.SetRoughness(0.45 if "glas" in p else 0.35 if "drehknopf" in p else 0.55)
        a.SetPosition(*(offs or {}).get(p, (0, 0, 0))); ren.AddActor(a)
    if "platine_glas" in parts and os.path.exists(SCREEN):
        x0, x1, y0, y1, z = GLASS; o = (offs or {}).get("platine_glas", (0, 0, 0))
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2 + 1.0
        rd = vtk.vtkPNGReader(); rd.SetFileName(SCREEN); rd.Update(); H = rd.GetOutput().GetDimensions()[1]
        c = vtk.vtkExtractVOI(); c.SetInputConnection(rd.GetOutputPort()); c.SetVOI(21, 498, H - 659, H - 22, 0, 0)
        ch = vtk.vtkImageChangeInformation(); ch.SetInputConnection(c.GetOutputPort()); ch.SetOutputExtentStart(0, 0, 0)
        t = vtk.vtkTexture(); t.SetInputConnection(ch.GetOutputPort()); t.InterpolateOn(); t.MipmapOn()
        pl = vtk.vtkPlaneSource(); w, h = 43.2, 57.6
        pl.SetOrigin(cx - w / 2, cy - h / 2, z); pl.SetPoint1(cx + w / 2, cy - h / 2, z); pl.SetPoint2(cx - w / 2, cy + h / 2, z)
        m = vtk.vtkPolyDataMapper(); m.SetInputConnection(pl.GetOutputPort())
        a = vtk.vtkActor(); a.SetMapper(m); a.SetTexture(t); a.GetProperty().LightingOff(); a.SetPosition(*o); ren.AddActor(a)
    cam = ren.GetActiveCamera(); f = focus; L = sum(e * e for e in eye) ** .5
    cam.SetFocalPoint(*f); cam.SetPosition(*[f[i] + eye[i] / L * dist for i in range(3)]); cam.SetViewUp(*up); cam.SetViewAngle(angle)
    ren.ResetCameraClippingRange()
    win = vtk.vtkRenderWindow(); win.SetOffScreenRendering(1); win.SetMultiSamples(8); win.SetSize(*size); win.AddRenderer(ren)
    aa = vtk.vtkSSAAPass(); aa.SetDelegatePass(vtk.vtkRenderStepsPass()); ren.SetPass(aa)
    win.Render()
    g = vtk.vtkWindowToImageFilter(); g.SetInput(win); g.ReadFrontBufferOff(); g.Update()
    w = vtk.vtkPNGWriter(); w.SetFileName(os.path.join(IMG, name + ".png")); w.SetInputConnection(g.GetOutputPort()); w.Write()
    print("Bild", name)


if __name__ == "__main__":
    os.makedirs(IMG, exist_ok=True)
    A = CASE + BOARD
    scene("front", A, (0.75, -1.0, 1.35), focus=(29.5, 58, -8), up=(0, 0.5, 1), dist=330)
    scene("gerade", A, (0, 0, 1), focus=(29.5, 61.5, 0), dist=300, size=(1000, 1300))
    scene("rueck", A, (-0.8, 0.55, -1.2), focus=(29.5, 60, -16), dist=340)
    scene("unten", A, (0.35, -1.0, 0.35), focus=(29.5, 20, -10), up=(0, 0, 1), dist=230)
    scene("klinke", A, (-0.25, -1.0, 0.45), focus=(38, -5, -13), up=(0, 0, 1), dist=125, cols={**HELL, "platine_klinke": (0.6, 0.45, 0.1)})
    scene("clip", A, (1, -0.45, -0.75), focus=(29.5, 72, -34), up=(0, 1, 0.2), dist=215, cols=HELL)
    scene("knopf", ["drehknopf_links"], (1, -0.35, 0.45), focus=(-10, 97, -7), up=(0, 0, 1), dist=48, cols={"drehknopf_links": (0.45, 0.48, 0.52)}, size=(1000, 800))
    scene("seite", A, (1, 0, 0.0), focus=(29.5, 61.5, -14), up=(0, 0, 1), dist=320, size=(1500, 700), angle=28)
    scene("innen_rueck", ["rueckschale"], (-0.5, -0.7, 1.3), focus=(29.5, 60, -10), up=(0, 0.5, 1), dist=330, cols=HELL)
    scene("innen_front", ["frontschale", "tasten", "tastenhalter"], (0.5, -0.7, -1.3), focus=(29.5, 60, 5), up=(0, 0.6, -1), dist=330, cols=HELL)
    ant = ["platine_antenne", "platine_sma", "platine_kabel"]
    scene("antenne", ["rueckschale", "antennenklemme"] + ant[:2], (-0.35, -0.5, 1.2), focus=(33, 68, -14), up=(0, 0.5, 1), dist=330, cols=HELL)
    scene("antenne_klemme", ["rueckschale", "antennenklemme"] + ant, (-0.55, -0.75, 1.0), focus=(53, 112, -14), up=(0, 0.5, 1), dist=125, cols=HELL,
          offs={"antennenklemme": (0, 0, 14)})
    scene("antenne_akku", ["rueckschale", "antennenklemme", "platine_akku", "platine_klinke", "platine_xlr", "platine_drehgeber"] + ant, (0, 0, 1),
          focus=(29.5, 66, 0), dist=300, size=(1000, 1300), cols=HELL)
    ex = {p: (0, 0, 30) for p in BOARD}
    ex.update({p: (0, 0, 6) for p in ant}, antennenklemme=(0, 0, 16))
    ex.update(frontschale=(0, 0, 78), logo_einlage=(0, 0, 90), tasten=(0, 0, 60), tastenhalter=(0, 0, 50), drehknopf_links=(-28, 0, 30), drehknopf_rechts=(28, 0, 30),
              s1_kappe=(14, 0, 0), clip=(0, 0, -30))
    for p in ("platine_glas", "platine_s3"):
        ex[p] = (0, 0, 44)
    scene("explo", A, (0.95, -1.0, 0.62), focus=(29.5, 60, 14), up=(0, 0, 1), dist=460, offs=ex)
