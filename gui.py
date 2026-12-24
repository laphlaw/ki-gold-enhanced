"""Desktop front end. All heavy work stays on one worker thread."""

import contextlib, queue, threading, tkinter as tk
from pathlib import Path
from tkinter import ttk, filedialog, messagebox


def show(rebuild):
    root = tk.Tk()
    root.title("KI Gold Enhanced")
    root.minsize(660, 420)
    box = ttk.Frame(root, padding=24)
    box.pack(fill="both", expand=True)
    box.columnconfigure(1, weight=1)
    ttk.Label(box, text="KI Gold Enhanced", font=("Helvetica", 24, "bold")).grid(
        row=0, column=0, columnspan=4, sticky="w"
    )
    ttk.Label(
        box, text="Arcade movies and animated portraits  •  USA Rev 2  /  KI2 v1.4"
    ).grid(row=1, column=0, columnspan=4, sticky="w", pady=(4, 20))
    names = ["KI Gold ROM (.z64)", "KI2 Arcade ROM (.zip)", "KI2 Arcade Disk (.chd)", "Save as"]
    values = [tk.StringVar() for _ in names]
    controls = []

    def browse(i, folder=False):
        if i == 3:
            path = filedialog.asksaveasfilename(
                initialfile="Killer Instinct Gold.z64",
                defaultextension=".z64",
            )
        elif folder:
            path = filedialog.askdirectory()
        else:
            path = filedialog.askopenfilename(
                title=[
                    "KI Gold ROM — USA Rev 2 (.z64)",
                    "KI2 Arcade ROM — v1.4 (.zip)",
                    "KI2 Arcade Disk (.chd or .raw)",
                ][i]
            )
        if not path:
            return
        values[i].set(path)
        if i == 1 and not values[2].get():
            p = Path(path)
            for disk in [
                p / "kinst2.chd",
                p.with_suffix("") / "kinst2.chd",
                p.parent / "kinst2.chd",
            ]:
                if disk.is_file():
                    values[2].set(str(disk))
                    break

    for i, name in enumerate(names):
        ttk.Label(box, text=name).grid(row=i + 2, column=0, sticky="w", padx=(0, 12))
        entry = ttk.Entry(box, textvariable=values[i], width=38)
        entry.grid(row=i + 2, column=1, sticky="ew", pady=5)
        button = ttk.Button(
            box, text="ZIP…" if i == 1 else "Choose…", command=lambda n=i: browse(n)
        )
        button.grid(row=i + 2, column=2, columnspan=1 if i == 1 else 2, sticky="ew")
        controls.extend([button, entry])
    folder = ttk.Button(box, text="Folder…", command=lambda: browse(1, True))
    folder.grid(row=3, column=3)
    controls.append(folder)
    status = tk.StringVar()
    progress = ttk.Progressbar(box, mode="indeterminate")
    progress.grid(row=6, column=0, columnspan=4, pady=(22, 8), sticky="ew")
    ttk.Label(box, textvariable=status, wraplength=590).grid(
        row=7, column=0, columnspan=4, sticky="w"
    )
    events = queue.Queue()

    class Log:
        def write(self, s):
            if s.strip():
                events.put(("log", s.strip()))

        def flush(self):
            pass

    def worker(args):
        try:
            with contextlib.redirect_stdout(Log()), contextlib.redirect_stderr(Log()):
                rebuild(*args)
        except Exception as e:
            events.put(("error", str(e) or type(e).__name__))
        else:
            events.put(("done", str(args[-1])))

    def poll():
        while not events.empty():
            kind, msg = events.get()
            if kind == "log":
                status.set(msg.splitlines()[0])
                continue
            progress.stop()
            for w in controls:
                w.configure(state="normal")
            root.protocol("WM_DELETE_WINDOW", root.destroy)
            if kind == "error":
                status.set("Build stopped.")
                messagebox.showerror("KI Gold Enhanced", msg)
            else:
                status.set("Verified 62.94 MiB ROM. Ready for Ares or SummerCart.")
                messagebox.showinfo("ROM verified", msg)
            return
        root.after(120, poll)

    def start():
        if not all(v.get().strip() for v in values):
            messagebox.showwarning(
                "Missing files", "Choose all three inputs and a new output filename."
            )
            return
        args = [Path(v.get()).expanduser().resolve() for v in values]
        for w in controls:
            w.configure(state="disabled")
        root.protocol(
            "WM_DELETE_WINDOW",
            lambda: messagebox.showinfo(
                "Build running", "Please wait for the current build to finish."
            ),
        )
        progress.start()
        threading.Thread(target=worker, args=(args,)).start()
        poll()

    button = ttk.Button(box, text="Build ROM", command=start)
    button.grid(row=8, column=0, columnspan=4, sticky="e", pady=(18, 0))
    controls.append(button)
    root.mainloop()
