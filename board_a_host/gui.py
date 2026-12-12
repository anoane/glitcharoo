"""Tk desktop waveform editor, generated operation forms and live evidence console."""

import json
import math
import queue
import threading
import tkinter as tk
from functools import partial
from pathlib import Path
from tkinter import filedialog, messagebox, ttk
from typing import Any

from . import capabilities, engine, waveform
from .common import decode, encode, read
from .store import Store

# Tk callbacks present unexpected errors to the operator; an exception must
# not escape the event loop and silently stop later status or cleanup actions.


class ParameterForm(ttk.Frame):
    def __init__(self, parent, parameters, changed=None):
        super().__init__(parent)
        self.parameters = parameters
        self.widgets: dict[str, tk.Text] = {}
        self.variables: dict[str, tk.Variable] = {}
        self.changed = changed
        self.columnconfigure(1, weight=1)
        for row, (name, spec) in enumerate(parameters.items()):
            unit = " (" + spec["unit"] + ")" if spec.get("unit") else ""
            ttk.Label(self, text=name.replace("_", " ") + unit).grid(
                row=row, column=0, sticky="nw", padx=4, pady=4
            )
            default = spec.get("default", "")
            kind = spec["type"]
            if kind == "json":
                box = ttk.Frame(self)
                box.grid(row=row, column=1, sticky="nsew", padx=4, pady=3)
                box.columnconfigure(0, weight=1)
                json_widget = tk.Text(
                    box, height=3, width=48, wrap="word", font=("TkFixedFont", 9)
                )
                json_widget.grid(row=0, column=0, sticky="ew")
                json_widget.insert(
                    "1.0", json.dumps(default if default != "" else {}, indent=2)
                )
                self.widgets[name] = json_widget
                ttk.Button(
                    box, text="Load JSON", command=partial(self.load_json, json_widget)
                ).grid(row=0, column=1, padx=3)
                if changed:

                    def on_key(_event):
                        changed()

                    json_widget.bind("<KeyRelease>", on_key)
            elif kind == "boolean":
                bool_var = tk.BooleanVar(value=bool(default))
                self.variables[name] = bool_var
                ttk.Checkbutton(self, variable=bool_var, command=changed).grid(
                    row=row, column=1, sticky="w"
                )
            else:
                text_var = tk.StringVar(value=str(default))
                self.variables[name] = text_var
                entry_widget: tk.Widget
                if kind == "enum":
                    entry_widget = ttk.Combobox(
                        self,
                        textvariable=text_var,
                        values=spec["choices"],
                        state="readonly",
                        width=28,
                    )
                else:
                    entry_widget = ttk.Entry(self, textvariable=text_var, width=35)
                entry_widget.grid(row=row, column=1, sticky="ew", padx=4, pady=3)
                if kind == "binary":
                    ttk.Button(
                        self, text="Browse", command=partial(self.browse, text_var)
                    ).grid(row=row, column=2)
                if changed:

                    def on_write(*_args):
                        changed()

                    text_var.trace_add("write", on_write)

    def browse(self, var):
        path = filedialog.askopenfilename(parent=self)
        if path:
            var.set(path)

    def load_json(self, widget):
        path = filedialog.askopenfilename(
            parent=self, filetypes=[("JSON", "*.json"), ("All", "*")]
        )
        if path:
            try:
                value = decode(read(path))
                widget.delete("1.0", "end")
                widget.insert("1.0", json.dumps(value, indent=2))
                self.changed and self.changed()
            except Exception as e:  # noqa: BLE001
                messagebox.showerror("JSON", str(e), parent=self)

    def get(self):
        out = {}
        for name, spec in self.parameters.items():
            kind = spec["type"]
            if kind == "json":
                text = self.widgets[name].get("1.0", "end").strip()
                if text in ("", "null") and not spec.get("required"):
                    continue
                if text.startswith(("{", "[")):
                    out[name] = decode(text)
                else:
                    out[name] = text
            else:
                value = self.variables[name].get()
                if value == "" and not spec.get("required"):
                    continue
                out[name] = (
                    int(value)
                    if kind == "integer"
                    else float(value)
                    if kind == "number"
                    else value
                )
        return out

    def set(self, values):
        for name, value in values.items():
            if name in self.widgets:
                self.widgets[name].delete("1.0", "end")
                self.widgets[name].insert("1.0", json.dumps(value, indent=2))
            elif name in self.variables:
                self.variables[name].set(value)

    def destroy(self):
        super().destroy()
        # Release Tk variables on the GUI thread before a worker can collect them.
        self.widgets.clear()
        self.variables.clear()
        self.changed = None


class Plot(ttk.Frame):
    colors = (
        "#2563eb",
        "#c2410c",
        "#0f766e",
        "#a21caf",
        "#475569",
        "#0369a1",
        "#be123c",
        "#4338ca",
    )

    def __init__(self, parent):
        super().__init__(parent)
        self.data = None
        self.annotations = []
        self.range = None
        self.on_edit = None
        self.scatter = []
        self.x_axis = tk.StringVar(value="iteration")
        self.y_axis = tk.StringVar(value="score")
        bar = ttk.Frame(self)
        bar.pack(fill="x")
        self.note = tk.StringVar(value="No dataset selected")
        ttk.Label(bar, textvariable=self.note).pack(side="left")
        ttk.Button(bar, text="Reset zoom", command=self.reset).pack(side="right")
        axes = ttk.Frame(self)
        axes.pack(fill="x")
        self.x_select = ttk.Combobox(
            axes,
            textvariable=self.x_axis,
            values=["iteration"],
            width=18,
            state="readonly",
        )
        self.y_select = ttk.Combobox(
            axes, textvariable=self.y_axis, values=["score"], width=18, state="readonly"
        )
        ttk.Label(axes, text="Exploration X / Y").pack(side="left")
        self.x_select.pack(side="left")
        self.y_select.pack(side="left")
        self.x_select.bind("<<ComboboxSelected>>", lambda e: self.reset())
        self.y_select.bind("<<ComboboxSelected>>", lambda e: self.reset())
        self.canvas = tk.Canvas(
            self,
            bg="#ffffff",
            height=330,
            highlightthickness=1,
            highlightbackground="#cbd5e1",
        )
        self.canvas.pack(fill="both", expand=True)
        self.canvas.bind("<Configure>", lambda e: self.draw())
        self.canvas.bind("<Motion>", self.hover)
        self.canvas.bind("<MouseWheel>", self.zoom)
        self.canvas.bind("<Button-4>", lambda e: self.zoom(e, 1))
        self.canvas.bind("<Button-5>", lambda e: self.zoom(e, -1))
        self.canvas.bind("<Button-1>", self.edit)
        self.axes = None

    def show(self, doc, annotations=None):
        self.data = doc
        self.annotations = annotations or []
        self.range = None
        rows = (
            doc.get("iterations", doc.get("results", []))
            if isinstance(doc, dict)
            else []
        )
        params = list(rows[0].get("parameters", {})) if rows else []
        self.x_select.configure(values=["iteration"] + params)
        self.y_select.configure(values=["score"] + params)
        self.x_axis.set(params[0] if params else "iteration")
        self.y_axis.set(params[1] if len(params) > 1 else "score")
        self.draw()

    def reset(self):
        self.range = None
        self.draw()

    def points(self):
        self.scatter = []
        if not isinstance(self.data, dict):
            return [], "time (s)", "voltage (V)"
        if "channels" in self.data and all(
            "samples" in ch for ch in self.data["channels"]
        ):
            return (
                [
                    (c["name"], [(s[1], s[2]) for s in c["samples"]])
                    for c in self.data["channels"]
                ],
                "time (s)",
                "voltage (V)",
            )
        if isinstance(self.data.get("trace"), dict):
            return (
                [
                    (c["name"], [(v[1], v[2]) for v in c["samples"]])
                    for c in self.data["trace"].get("channels", [])
                ],
                "time (s)",
                "voltage (V)",
            )
        rows = self.data.get("results", self.data.get("iterations", []))
        if rows:
            pts = []
            for i, r in enumerate(rows):
                score = r.get("score", r.get("objective"))
                params = r.get("parameters", {})
                x = (
                    i
                    if self.x_axis.get() == "iteration"
                    else params.get(self.x_axis.get())
                )
                y = (
                    score
                    if self.y_axis.get() == "score"
                    else params.get(self.y_axis.get())
                )
                if all(
                    type(v) in (int, float) and math.isfinite(v) for v in (x, y, score)
                ):
                    pts.append((x, y))
                    self.scatter.append((x, y, score, params))
            return (
                [("explored values · color = error", pts)],
                self.x_axis.get(),
                self.y_axis.get(),
            )
        return [], "time (s)", "voltage (V)"

    def draw(self):
        c = self.canvas
        c.delete("all")
        series, xlabel, ylabel = self.points()
        pts = [p for _, seq in series for p in seq]
        if not pts:
            return
        w = max(c.winfo_width(), 280)
        h = max(c.winfo_height(), 180)
        left, r, t, b = 60, w - 20, 28, h - 42
        x0 = min(x for x, y in pts)
        x1 = max(x for x, y in pts)
        y0 = min(y for x, y in pts)
        y1 = max(y for x, y in pts)
        if self.range:
            x0, x1 = self.range
        if x1 <= x0:
            x1 = x0 + 1
        margin = max((y1 - y0) * 0.08, 0.001)
        y0 -= margin
        y1 += margin
        self.axes = (left, r, t, b, x0, x1, y0, y1)

        def xy(x, y):
            return left + (x - x0) / (x1 - x0) * (r - left), b - (y - y0) / (
                y1 - y0
            ) * (b - t)

        for i in range(6):
            x = x0 + (x1 - x0) * i / 5
            y = y0 + (y1 - y0) * i / 5
            px, _ = xy(x, y0)
            _, py = xy(x0, y)
            c.create_line(left, py, r, py, fill="#e2e8f0")
            c.create_text(left - 5, py, text=f"{y:.4g}", anchor="e", fill="#475569")
            c.create_text(px, b + 14, text=f"{x:.4g}", fill="#475569")
        c.create_text((left + r) / 2, h - 8, text=xlabel)
        c.create_text(4, 8, text=ylabel, anchor="nw")
        for j, (name, seq) in enumerate(series):
            color = self.colors[j % len(self.colors)]
            points = []
            for x, y in seq:
                if x0 <= x <= x1:
                    points.extend(xy(x, y))
            if len(points) >= 4 and not self.scatter:
                c.create_line(*points, fill=color, width=1.5)
            elif len(points) == 2:
                c.create_oval(
                    points[0] - 2,
                    points[1] - 2,
                    points[0] + 2,
                    points[1] + 2,
                    fill=color,
                    outline=color,
                )
            c.create_text(left + j * 130, 10, text=name[:20], anchor="w", fill=color)
        if self.scatter:
            lo = min(p[2] for p in self.scatter)
            hi = max(p[2] for p in self.scatter)
            for x, y, z, parameters in self.scatter:
                if x0 <= x <= x1:
                    px, py = xy(x, y)
                    f = 0 if hi == lo else (z - lo) / (hi - lo)
                    color = f"#{int(40 + 190 * f):02x}{int(150 - 85 * f):02x}{int(220 - 170 * f):02x}"
                    c.create_oval(
                        px - 4, py - 4, px + 4, py + 4, fill=color, outline="white"
                    )
            c.create_text(r, t, text=f"error {lo:.4g} .. {hi:.4g}", anchor="ne")
        for a in self.annotations[:300]:
            x = a.get("timestamp_s", a.get("start_s"))
            if isinstance(x, (int, float)) and x0 <= x <= x1:
                px, _ = xy(x, y0)
                c.create_line(px, t, px, b, fill="#be123c", dash=(2, 4))
        self.note.set("Scroll to zoom · move for coordinates · lines are interpolation")

    def hover(self, event):
        if not self.axes:
            return
        left, r, t, b, x0, x1, y0, y1 = self.axes
        x = x0 + (event.x - left) / (r - left) * (x1 - x0)
        y = y1 - (event.y - t) / (b - t) * (y1 - y0)
        self.note.set(
            f"cursor x={x:.8g}, y={y:.8g} · {len(self.annotations)} annotations"
        )
        if self.scatter:
            point = min(
                self.scatter,
                key=lambda p: (
                    ((p[0] - x) / (x1 - x0)) ** 2 + ((p[1] - y) / (y1 - y0)) ** 2
                ),
            )
            self.note.set(f"error={point[2]:.8g} · " + str(point[3]))

    def zoom(self, event, direction=None):
        if not self.axes:
            return
        left, r, _, _, x0, x1, _, _ = self.axes
        center = x0 + (event.x - left) / (r - left) * (x1 - x0)
        factor = 0.8 if (direction or event.delta) > 0 else 1.25
        self.range = (center + (x0 - center) * factor, center + (x1 - center) * factor)
        self.draw()

    def edit(self, event):
        if self.on_edit and self.axes:
            left, r, t, b, x0, x1, y0, y1 = self.axes
            if left <= event.x <= r and t <= event.y <= b:
                self.on_edit(
                    x0 + (event.x - left) / (r - left) * (x1 - x0),
                    y1 - (event.y - t) / (b - t) * (y1 - y0),
                )


class Application:
    def __init__(self, root, db):
        self.root = root
        self.db = db
        self.store = Store(db)
        self.events: queue.Queue[tuple[str, Any]] = queue.Queue()
        self.worker = None
        self.cancel = threading.Event()
        self.preview = None
        self.pending = None
        self.result = None
        root.title("DemoTest V6.1 — Acquisition and waveform laboratory")
        root.geometry("1380x900")
        root.minsize(1000, 700)
        header = ttk.Frame(root, padding=10)
        header.pack(fill="x")
        ttk.Label(
            header, text="DemoTest V6.1", font=("TkDefaultFont", 18, "bold")
        ).pack(side="left")
        ttk.Label(
            header,
            text="Compiled firmware · software validation · physical operation pending",
        ).pack(side="left", padx=20)
        self.status = tk.StringVar(value="Ready")
        ttk.Label(root, textvariable=self.status, padding=6).pack(
            side="bottom", fill="x"
        )
        self.tabs = ttk.Notebook(root)
        self.tabs.pack(fill="both", expand=True, padx=10, pady=6)
        self.editor_tab = ttk.Frame(self.tabs)
        self.ops_tab = ttk.Frame(self.tabs)
        self.history_tab = ttk.Frame(self.tabs)
        self.caps_tab = ttk.Frame(self.tabs)
        for text, tab in [
            ("Waveform editor", self.editor_tab),
            ("Operations / Live observation", self.ops_tab),
            ("Experiment history", self.history_tab),
            ("Capabilities / Resources", self.caps_tab),
        ]:
            self.tabs.add(tab, text=text)
        self.make_editor()
        self.make_operations()
        self.make_history()
        self.make_caps()
        root.protocol("WM_DELETE_WINDOW", self.close)
        self.poll_id = root.after(50, self.poll)

    def scroll_frame(self, parent):
        frame = ttk.Frame(parent)
        canvas = tk.Canvas(frame, highlightthickness=0, width=490)
        scroll = ttk.Scrollbar(frame, orient="vertical", command=canvas.yview)
        body = ttk.Frame(canvas)
        window = canvas.create_window(0, 0, window=body, anchor="nw")
        body.bind(
            "<Configure>", lambda e: canvas.configure(scrollregion=canvas.bbox("all"))
        )
        canvas.bind(
            "<Configure>", lambda e: canvas.itemconfigure(window, width=e.width)
        )
        canvas.configure(yscrollcommand=scroll.set)
        canvas.pack(side="left", fill="both", expand=True)
        scroll.pack(side="right", fill="y")
        return frame, body

    def make_editor(self):
        pane = ttk.Panedwindow(self.editor_tab, orient="horizontal")
        pane.pack(fill="both", expand=True)
        left, body = self.scroll_frame(pane)
        right = ttk.Frame(pane)
        pane.add(left, weight=2)
        pane.add(right, weight=3)
        self.wave_form = ParameterForm(
            body, capabilities.WAVEFORM_PARAMETERS, self.schedule_preview
        )
        self.wave_form.pack(fill="x")
        bar = ttk.Frame(right)
        bar.pack(fill="x", pady=6)
        for title, call in [
            ("Preview", self.update_preview),
            ("Save definition", self.export_definition),
            ("Load definition", self.import_definition),
            ("Import trace", self.import_trace),
            ("Record waveform", self.save_waveform),
            ("Compile for standalone", self.compile_waveform),
        ]:
            ttk.Button(bar, text=title, command=call).pack(side="left", padx=2)
        self.wave_plot = Plot(right)
        self.wave_plot.pack(fill="both", expand=True)
        self.wave_plot.on_edit = self.edit_point
        ttk.Label(
            right,
            text="Table shape: click the graph to edit the nearest table point. Playback uses a separate isolated fixture.",
        ).pack(fill="x", pady=5)
        self.wave_text = tk.Text(right, height=12, wrap="word", font=("TkFixedFont", 9))
        self.wave_text.pack(fill="both", expand=True)
        self.root.after(20, self.update_preview)

    def schedule_preview(self):
        if not hasattr(self, "wave_form"):
            return
        if self.pending:
            self.root.after_cancel(self.pending)
        self.pending = self.root.after(300, self.update_preview)

    def wave_definition(self):
        values = self.wave_form.get()
        shape = values["shape"]
        if shape != "table":
            values.pop("table", None)
        if shape != "piecewise":
            values.pop("pieces", None)
        if shape != "concatenate":
            values.pop("segments", None)
        if "period_s" in values:
            values.pop("frequency_hz", None)
        if shape == "concatenate":
            values.pop("frequency_hz", None)
            values.pop("period_s", None)
        values["schema"] = "demotest.waveform/1"
        return values

    def update_preview(self):
        self.pending = None
        try:
            config = self.wave_definition()
            self.preview = waveform.render(config)
            self.wave_plot.show(self.preview)
            self.show_text(
                self.wave_text,
                {
                    "valid": True,
                    "samples": len(self.preview["channels"][0]["samples"]),
                    "classification": self.preview["classification"],
                    "definition": config,
                },
            )
            self.status.set(
                "Numerical waveform valid; voltage predictions are not electrical measurements"
            )
        except Exception as e:  # noqa: BLE001
            self.status.set("Waveform validation: " + str(e))
            self.show_text(self.wave_text, {"valid": False, "error": str(e)})

    def edit_point(self, t, v):
        try:
            cfg = self.wave_definition()
            if cfg["shape"] != "table":
                return
            table = cfg["table"]
            frequency = (
                1 / cfg["period_s"] if "period_s" in cfg else cfg["frequency_hz"]
            )
            phase = (t * frequency + cfg["phase_turns"]) % 1
            index = round(phase * len(table)) % len(table)
            if cfg["amplitude_v"] == 0:
                raise ValueError(
                    "nonzero amplitude required to edit normalized samples"
                )
            table[index] = max(
                -1.0,
                min(
                    1.0, (v - cfg["baseline_v"] - cfg["offset_v"]) / cfg["amplitude_v"]
                ),
            )
            self.wave_form.set({"table": table})
            self.update_preview()
        except Exception as e:  # noqa: BLE001
            self.status.set(str(e))

    def export_definition(self):
        path = filedialog.asksaveasfilename(parent=self.root, defaultextension=".json")
        if path:
            try:
                Path(path).write_bytes(encode(self.wave_definition()))
                self.status.set("Saved waveform definition")
            except Exception as e:  # noqa: BLE001
                self.error(e)

    def import_definition(self):
        path = filedialog.askopenfilename(
            parent=self.root, filetypes=[("Waveform JSON", "*.json")]
        )
        if path:
            try:
                self.wave_form.set(decode(read(path)))
                self.update_preview()
            except Exception as e:  # noqa: BLE001
                self.error(e)

    def import_trace(self):
        path = filedialog.askopenfilename(
            parent=self.root, filetypes=[("Trace JSON", "*.json")]
        )
        if path:
            try:
                trace = decode(read(path))
                channel = trace["channels"][0]
                start = channel["samples"][0][1]
                period = channel["samples"][-1][1] - start
                result = engine.execute(
                    self.store,
                    "trace-to-waveform",
                    {
                        "trace": path,
                        "channel": channel["name"],
                        "start_s": start,
                        "period_s": period,
                    },
                )
                self.wave_form.set(result["result"]["definition"])
                self.update_preview()
                self.refresh_history()
            except Exception as e:  # noqa: BLE001
                self.error(e)

    def save_waveform(self):
        try:
            self.run("waveform", {"definition": self.wave_definition()})
        except Exception as e:  # noqa: BLE001
            self.error(e)

    def compile_waveform(self):
        try:
            self.run(
                "compile-waveform",
                {"definition": self.wave_definition(), "reference_v": 3.3},
            )
        except Exception as e:  # noqa: BLE001
            self.error(e)

    def make_operations(self):
        top = ttk.Frame(self.ops_tab, padding=6)
        top.pack(fill="x")
        self.operation = tk.StringVar(value="recognize")
        ttk.Label(top, text="Operation").pack(side="left")
        self.operation_box = ttk.Combobox(
            top,
            textvariable=self.operation,
            values=list(capabilities.OPERATIONS),
            state="readonly",
            width=28,
        )
        self.operation_box.pack(side="left", padx=6)
        self.operation_box.bind(
            "<<ComboboxSelected>>", lambda e: self.select_operation()
        )
        ttk.Button(top, text="Run", command=self.run_selected).pack(side="left", padx=3)
        ttk.Button(top, text="Cancel acquisition", command=self.cancel.set).pack(
            side="left", padx=3
        )
        ttk.Button(top, text="List serial ports", command=self.list_ports).pack(
            side="left", padx=3
        )
        ttk.Button(top, text="Export result JSON", command=self.export_result).pack(
            side="right"
        )
        ttk.Button(
            top, text="Open definition in editor", command=self.edit_result
        ).pack(side="right")
        pane = ttk.Panedwindow(self.ops_tab, orient="horizontal")
        pane.pack(fill="both", expand=True)
        left, body = self.scroll_frame(pane)
        self.form_body = body
        right = ttk.Frame(pane)
        pane.add(left, weight=2)
        pane.add(right, weight=3)
        self.op_plot = Plot(right)
        self.op_plot.pack(fill="both", expand=True)
        self.op_text = tk.Text(right, height=18, wrap="none", font=("TkFixedFont", 9))
        self.op_text.pack(fill="both", expand=True)
        self.operation_form = None
        self.select_operation()

    def select_operation(self):
        if self.operation_form:
            self.operation_form.destroy()
        self.operation_form = ParameterForm(
            self.form_body, capabilities.OPERATIONS[self.operation.get()]["parameters"]
        )
        self.operation_form.pack(fill="x")
        self.status.set(capabilities.OPERATIONS[self.operation.get()]["title"])

    def run_selected(self):
        try:
            form = self.operation_form
            if form is None:
                raise ValueError("select an operation first")
            self.run(self.operation.get(), form.get())
        except Exception as e:  # noqa: BLE001
            self.error(e)

    def run(self, name, parameters):
        if self.worker and self.worker.is_alive():
            raise ValueError("wait for the running operation or cancel acquisition")
        self.cancel.clear()
        self.tabs.select(self.ops_tab)
        self.status.set("Running " + name)
        self.live_rows = []

        def task():
            try:
                with Store(self.db) as db:
                    out = engine.execute(
                        db,
                        name,
                        parameters,
                        progress=lambda x: self.events.put(("progress", x)),
                        cancel=self.cancel,
                    )
                self.events.put(("result", out))
            except Exception as e:  # noqa: BLE001
                self.events.put(
                    (
                        "error",
                        {
                            "error": str(e),
                            "experiment_id": getattr(e, "experiment_id", None),
                        },
                    )
                )

        self.worker = threading.Thread(target=task, daemon=True)
        self.worker.start()

    def poll(self):
        try:
            while True:
                kind, value = self.events.get_nowait()
                if kind == "result":
                    self.result = value
                    self.show_text(self.op_text, value)
                    self.op_plot.show(value["result"])
                    self.refresh_history()
                    self.status.set(value["status"] + " · " + value["experiment_id"])
                    self.overlay_input(value)
                elif kind == "error":
                    self.show_text(self.op_text, value)
                    self.status.set("Failed: " + value["error"])
                    self.refresh_history()
                elif kind == "progress":
                    self.status.set(
                        "Acquisition: "
                        + str(value.get("records", 0))
                        + " records · "
                        + json.dumps(value.get("status", {}))
                    )
                    line = value.get("line", {})
                    if line.get("kind") == "R":
                        self.live_rows.append(line)
                        if len(self.live_rows) % 10 == 0:
                            start = self.live_rows[0]["tick_us"]
                            channels = []
                            for k, name in enumerate(("LINE", "OUT", "SENSE")):
                                rows = [
                                    r
                                    for r in self.live_rows[-2000:]
                                    if r["channel"] == k
                                ]
                                if rows:
                                    channels.append(
                                        {
                                            "name": name,
                                            "samples": [
                                                [
                                                    i,
                                                    (
                                                        (r["tick_us"] - start)
                                                        & 0xFFFFFFFF
                                                    )
                                                    / 1e6,
                                                    r["mv"] / 1000,
                                                ]
                                                for i, r in enumerate(rows)
                                            ],
                                        }
                                    )
                            self.op_plot.show({"channels": channels})
        except queue.Empty:
            pass
        self.poll_id = self.root.after(50, self.poll)

    def overlay_input(self, out):
        data = out["result"]
        if not isinstance(data, dict):
            return
        experiment = self.store.get(out["experiment_id"])
        inputs = {}
        for a in experiment["artifacts"]:
            if a["role"] == "input" and a["media_type"] == "application/json":
                try:
                    inputs[a["name"]] = decode(
                        self.store.get_artifact(a["id"])["content"]
                    )
                except ValueError:
                    pass
        if "annotations" in data and "trace" in inputs:
            self.op_plot.show(inputs["trace"], data["annotations"])
        elif "reference" in inputs and "observed" in inputs:
            a = inputs["reference"]
            b = inputs["observed"]
            if "channels" in a and "channels" in b:
                self.op_plot.show(
                    {
                        "channels": [
                            dict(c, name="ref " + c["name"]) for c in a["channels"]
                        ]
                        + [dict(c, name="obs " + c["name"]) for c in b["channels"]]
                    }
                )

    def make_history(self):
        bar = ttk.Frame(self.history_tab, padding=6)
        bar.pack(fill="x")
        self.query = tk.StringVar()
        ttk.Entry(bar, textvariable=self.query, width=35).pack(side="left")
        for title, call in [
            ("Search", self.refresh_history),
            ("View", self.view_history),
            ("Offline replay", self.replay_history),
            ("Compare selected two", self.compare_history),
            ("Export bundle", self.export_history),
            ("Verify stored hashes", self.audit),
        ]:
            ttk.Button(bar, text=title, command=call).pack(side="left", padx=3)
        self.history = ttk.Treeview(
            self.history_tab,
            columns=("name", "operation", "status", "class", "created"),
            show="headings",
            selectmode="extended",
        )
        for name in ("name", "operation", "status", "class", "created"):
            self.history.heading(name, text=name)
            self.history.column(name, width=150)
        self.history.pack(fill="both", expand=True)
        self.history.bind("<Double-1>", lambda e: self.view_history())
        self.refresh_history()

    def refresh_history(self):
        self.history.delete(*self.history.get_children())
        for row in self.store.history(self.query.get()):
            self.history.insert(
                "",
                "end",
                iid=row["id"],
                values=(
                    row["label"],
                    row["operation"],
                    row["status"],
                    row["classification"],
                    row["created_utc"],
                ),
            )

    def selected(self):
        selected = self.history.selection()
        if not selected:
            raise ValueError("select an experiment")
        return selected[0]

    def view_history(self):
        try:
            row = self.store.get(self.selected())
            self.tabs.select(self.ops_tab)
            self.show_text(self.op_text, row)
            results = [a for a in row["artifacts"] if a["role"] == "result"]
            if results:
                self.result = {
                    "experiment_id": row["id"],
                    "result": decode(
                        self.store.get_artifact(results[0]["id"])["content"]
                    ),
                }
                self.op_plot.show(self.result["result"])
                self.overlay_input(self.result)
        except Exception as e:  # noqa: BLE001
            self.error(e)

    def replay_history(self):
        try:
            out = engine.replay(self.store, self.selected())
            self.result = out
            self.tabs.select(self.ops_tab)
            self.show_text(self.op_text, out)
            self.op_plot.show(out["result"])
            self.refresh_history()
        except Exception as e:  # noqa: BLE001
            self.error(e)

    def compare_history(self):
        try:
            chosen = self.history.selection()
            if len(chosen) != 2:
                raise ValueError("select exactly two experiments")
            self.show_text(self.op_text, self.store.side_by_side(*chosen))
            self.tabs.select(self.ops_tab)
        except Exception as e:  # noqa: BLE001
            self.error(e)

    def export_history(self):
        try:
            ident = self.selected()
            parent = filedialog.askdirectory(parent=self.root)
            if parent:
                self.store.export(ident, Path(parent) / ("experiment-" + ident))
                self.status.set("Exported experiment and exact source artifacts")
        except Exception as e:  # noqa: BLE001
            self.error(e)

    def edit_result(self):
        try:
            if not self.result or "definition" not in self.result["result"]:
                raise ValueError("Select a trace-to-waveform result")
            self.wave_form.set(self.result["result"]["definition"])
            self.update_preview()
            self.tabs.select(self.editor_tab)
        except Exception as e:  # noqa: BLE001
            self.error(e)

    def export_result(self):
        if self.result:
            path = filedialog.asksaveasfilename(
                parent=self.root, defaultextension=".json"
            )
            if path:
                Path(path).write_bytes(encode(self.result["result"]))

    def audit(self):
        self.show_text(self.op_text, self.store.audit())
        self.tabs.select(self.ops_tab)

    def list_ports(self):
        try:
            from .live import ports

            self.show_text(self.op_text, ports())
        except Exception as e:  # noqa: BLE001
            self.error(e)

    def make_caps(self):
        text = tk.Text(self.caps_tab, wrap="none", font=("TkFixedFont", 10))
        text.pack(fill="both", expand=True)
        self.show_text(text, capabilities.inventory())

    def show_text(self, widget, value):
        widget.configure(state="normal")
        widget.delete("1.0", "end")
        widget.insert("1.0", json.dumps(value, indent=2, allow_nan=False)[:150000])
        widget.configure(state="disabled")

    def error(self, e):
        self.status.set(str(e))
        messagebox.showerror("DemoTest", str(e), parent=self.root)

    def close(self):
        if self.worker and self.worker.is_alive():
            self.cancel.set()
            self.status.set(
                "Cancelling active acquisition; wait for its terminal report"
            )
            self.root.after(200, self.close)
            return
        if self.pending:
            self.root.after_cancel(self.pending)
        self.root.after_cancel(self.poll_id)
        self.store.close()
        self.root.destroy()


def launch(db):
    root = tk.Tk()
    Application(root, db)
    root.mainloop()
