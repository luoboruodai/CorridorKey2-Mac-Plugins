"""CorridorKey temporal shot for Nuke: reference graph + local CVT/MPS worker.
Graph attribution and licence: see ck2_shot_graph and CorridorKey-Nuke-LICENSE.txt.
"""
from pathlib import Path
import threading

import nuke
import ck2_shot_graph as graph
from ck2_shot_job import COLOURS, PATTERN, Runtime, Shot


_active = {}


def _button(group, name, label, fn):
    group.addKnob(nuke.PyScript_Knob(name, label, f"import ck2_shot; ck2_shot.{fn}(nuke.thisNode())"))


def _display_return(enc, ocio, colour):
    # CVT fg is straight linear for BOTH input modes. Undo its sRGB decode only for a display-fed plate.
    role = COLOURS[colour]
    for node in (enc, ocio):
        node["disable"].setValue(role is None)
    if role:
        ocio["in_colorspace"].setValue(role)
        ocio["out_colorspace"].setValue("scene_linear")


def _result_graph(plate, colour):
    rd = nuke.nodes.Read(name="Read_key", xpos=-200, ypos=-450)
    rd["raw"].setValue(True)
    rd["before"].setValue("black")
    rd["after"].setValue("black")
    enc = nuke.nodes.Expression(name="Encode_sRGB", inputs=[rd], xpos=-200, ypos=-270)
    graph._set_srgb_encode(enc)
    ocio = nuke.nodes.OCIOColorSpace(name="From_model", inputs=[enc], xpos=-200, ypos=-210)
    _display_return(enc, ocio, colour)
    return rd, graph.output_switch(plate, ocio)


def _point_read(rd, path, first, count):
    rd["file"].setValue(path)
    for k in ("first", "origfirst"):
        rd[k].setValue(0)
    for k in ("last", "origlast"):
        rd[k].setValue(count - 1)
    rd["frame_mode"].setValue("start at")
    rd["frame"].setValue(str(first))
    rd["reload"].execute()


def create():
    selected = nuke.selectedNodes()
    g = nuke.createNode("Group", inpanel=False)
    g.setName("CorridorKeyShot1", uncollide=True)
    g["tile_color"].setValue(0x1FA35AFF)
    g.addKnob(nuke.Tab_Knob("ck_shot", "CorridorKey Shot"))
    g.addKnob(nuke.Text_Knob("info", "", "Local Apple GPU · straight foreground EXRs · no baked despill"))

    def add(knob, value=None, tip=None):
        g.addKnob(knob)
        if value is not None:
            knob.setValue(value)
        if tip:
            knob.setTooltip(tip)
        knob.setFlag(nuke.NO_ANIMATION)
        return knob

    add(nuke.File_Knob("cache_dir", "cache folder"), tip="Absolute folder for generations. Previous keys are never removed.")
    for name in ("first", "last"):
        add(nuke.Int_Knob("range_" + name, name), int(nuke.root()[name + "_frame"].value()))
    _button(g, "from_input", "From input", "graph.range_from_input")
    _button(g, "from_viewer", "Viewer in/out", "graph.range_from_viewer")
    add(nuke.Enumeration_Knob("hint_mode", "hint", graph.HINT_MODES))
    add(nuke.Enumeration_Knob("hint_channel", "hint channel", graph.HINT_CHANNELS))
    trust = add(nuke.Double_Knob("hint_quality", "hint / carry trust"), 0.5,
                "Trust for the supplied matte and propagated hints. White keeps the subject.")
    trust.setRange(0, 1)
    add(nuke.Enumeration_Knob("model_colour", "plate to model", list(COLOURS)),
        tip="Display roles convert from working space (including ACEScg); CVT clips display values to 0–1. Working linear passes the working RGB values directly, retaining HDR.")
    add(nuke.Int_Knob("temporal_window", "temporal window"), 0, "0 = CVT memory planner. Precision is chosen for this Mac.")
    add(nuke.Boolean_Knob("allow_compressed_memory", "Run when apps hold compressed RAM (24 GB Macs)"), False,
        "CVT estimates free RAM from vm_stat plus an 8 GB HD baseline. On 24 GB Macs with AE open, macOS compressed memory makes that check fail even for HD window=1 (actual MPS peak measured ~5.5-6.7 GB). Enable for short/HD shots; physical memory limits still apply.")
    g.addKnob(nuke.Enumeration_Knob("output", "output", graph.OUTPUTS))
    _button(g, "run_shot", "Run shot", "run")
    _button(g, "cancel_shot", "Cancel", "cancel")
    _button(g, "make_read", "Create Read + Switch", "export_result")
    g.addKnob(nuke.Text_Knob("status", "", "Connect an opaque RGB plate and choose a cache folder."))
    for knob in (nuke.Boolean_Knob("ck_rendering"), nuke.String_Knob("ck_result_colour")):
        g.addKnob(knob)
        knob.setFlag(nuke.INVISIBLE)
    with g:
        plate, _, _ = graph.cache_graph()
        rd, output = _result_graph(plate, next(iter(COLOURS)))
        output["which"].setExpression("parent.output")
        ready = nuke.nodes.Switch(name="Switch_ready", inputs=[plate, output], xpos=0, ypos=0)
        ready["which"].setValue(0)
        nuke.nodes.Output(inputs=[ready], xpos=0, ypos=60)
    if len(selected) == 1:
        g.setInput(0, selected[0])
    if nuke.GUI:
        g.showControlPanel()
    return g


def _render(group, shot):
    to_model = group.node("To_model")
    role = COLOURS[shot.colour]
    to_model["disable"].setValue(role is None)
    if role:
        to_model["out_colorspace"].setValue(role)
    proxy = nuke.root()["proxy"]
    was_proxy = proxy.value()
    try:
        proxy.setValue(False)
        group["ck_rendering"].setValue(True)
        lengths = [("plate", shot.count)]
        if shot.hint != "none":
            lengths.append(("hint", 1 if shot.hint == "first" else shot.count))
        for kind, count in lengths:
            # Render at the real timeline frames. CVT sorts filenames lexically, which reverses negative frames.
            staging = shot.directory / ("render-" + kind)
            staging.mkdir()
            writer = group.node("Write_" + kind)
            writer["file"].setValue(str(staging / PATTERN))
            try:
                nuke.execute(writer, shot.first, shot.first + count - 1, 1)
            finally:
                writer["file"].setValue("")
            frames = sorted(staging.glob("*.exr"), key=lambda p: int(p.stem))
            if [int(p.stem) for p in frames] != list(range(shot.first, shot.first + count)):
                raise ValueError(f"Nuke did not render the requested {kind} range in {staging}.")
            for i, frame in enumerate(frames):
                frame.rename(shot.directory / kind / (PATTERN % i))
            staging.rmdir()
    finally:
        group["ck_rendering"].setValue(False)
        proxy.setValue(was_proxy)


def _export(group, path, first, count, colour):
    # Always a fresh snapshot: never look up, delete, rewire or reposition user nodes by an inferred name.
    with graph._parent_group(group):
        before = set(nuke.allNodes())
        x = max(n.xpos() + n.screenWidth() for n in before) + 450
        rd, output = _result_graph(group.input(0), colour)
        _point_read(rd, path, first, count)
        output["which"].setValue(int(group["output"].getValue()))
        for node in set(nuke.allNodes()) - before:
            node.setXYpos(x + node.xpos(), group.ypos() + 450 + node.ypos())
        rd.setName(group.name() + "_Read", uncollide=True)
        output.setName(group.name() + "_Switch", uncollide=True)
        output["label"].setValue("[lindex {{premult FG} {straight FG} {matte} {plate + alpha}} [value which]]")
    return output


def export_result(group):
    rd = group.node("Read_key")
    if not rd["file"].value():
        nuke.message("Run this shot before creating its Read + Switch.")
        return
    return _export(group, rd["file"].value(), int(rd["frame"].value()), int(rd["last"].value()) + 1,
                   group["ck_result_colour"].value())


def _finish(group, shot, path, error):
    _active.pop(group, None)
    try:
        group.fullName()  # may have been deleted while the worker was running
    except (ValueError, RuntimeError):
        return
    if error:
        group["status"].setValue(error)
        return
    _display_return(group.node("Encode_sRGB"), group.node("From_model"), shot.colour)
    _point_read(group.node("Read_key"), path, shot.first, shot.count)
    group["ck_result_colour"].setValue(shot.colour)
    group.node("Switch_ready")["which"].setValue(1)
    group["status"].setValue(f"Keyed {shot.first}–{shot.first+shot.count-1} · {shot.directory}")
    _export(group, path, shot.first, shot.count, shot.colour)


def run(group):
    if group in _active:
        nuke.message("A shot is already running on this node.")
        return
    _active[group] = None
    try:
        plate = group.input(0)
        hint = ("none", "first", "every")[int(group["hint_mode"].getValue())]
        if plate is None:
            raise ValueError("Connect a plate to input 0.")
        if len(nuke.views()) != 1 or plate.format().pixelAspect() != 1.0:
            raise ValueError("Use a single-view, square-pixel plate for the CVT EXR sequence.")
        if hint != "none":
            channel = "rgba." + group["hint_channel"].value()
            if group.input(1) is None or channel not in group.input(1).channels():
                raise ValueError(f"Connect a hint with {channel} to input 1, or choose no hint.")
        runtime = Runtime.configured()
        shot = Shot.new(group["cache_dir"].value(), int(group["range_first"].value()), int(group["range_last"].value()),
                        group["model_colour"].value(), hint, group["hint_quality"].value(),
                        int(group["temporal_window"].value()), bool(group["allow_compressed_memory"].value()))
        group["status"].setValue(f"Rendering plate and hints · {shot.directory}")
        _render(group, shot)
        proc = shot.launch(runtime, gui=nuke.GUI)
        _active[group] = proc
        group["status"].setValue(f"Keying locally · {shot.directory / 'worker.log'}")
    except Exception as exc:
        _active.pop(group, None)
        group["status"].setValue(str(exc))
        if nuke.GUI:
            nuke.message(str(exc))
            return
        raise

    def wait():
        try:
            path = shot.result(proc.wait())
        except Exception as exc:
            path, error = "", str(exc)
        else:
            error = ""
        args = (group, shot, path, error)
        if nuke.GUI:
            nuke.executeInMainThread(_finish, args)
        else:
            _finish(*args)
            if error:
                raise RuntimeError(error)

    if nuke.GUI:
        threading.Thread(target=wait, daemon=True).start()
    else:
        wait()


def cancel(group):
    proc = _active.get(group)
    if proc is not None and proc.poll() is None:
        proc.terminate()
        group["status"].setValue("Cancelling CVT worker…")
    else:
        nuke.message("No CVT worker is running for this node.")
