# SPDX-License-Identifier: MPL-2.0
"""Desktop front end to the same image-only builder used by the CLI."""
import queue
import subprocess
import sys
import threading
import tkinter as tk
from pathlib import Path
from tkinter import filedialog, ttk, messagebox


def main():
    root = tk.Tk()
    root.title("AmiPi Direct  •  CM5")
    panel = ttk.Frame(root, padding=18)
    panel.pack(fill="both", expand=True)
    panel.columnconfigure(1, weight=1)
    ttk.Label(panel, text="Create a new system image", font=("TkDefaultFont", 16, "bold")).grid(
        row=0, columnspan=3, sticky="w")
    ttk.Label(panel, text="Persistent writes by default. Keep the image private.").grid(
        row=1, columnspan=3, pady=10, sticky="w")
    paths = [tk.StringVar() for _ in range(5)]

    def choose(i):
        if i == 4:
            name = filedialog.asksaveasfilename(defaultextension=".img", initialfile="Direct.img")
        else:
            name = filedialog.askopenfilename()
        if name:
            paths[i].set(name)

    for i, label in enumerate(("Classic FE ISO", "Update 1", "Update 2", "Update 3", "New .img file")):
        ttk.Label(panel, text=label).grid(row=i+2, column=0, sticky="w")
        ttk.Entry(panel, textvariable=paths[i], width=50).grid(row=i+2, column=1, sticky="ew", padx=8)
        ttk.Button(panel, text="Browse…", command=lambda i=i: choose(i)).grid(row=i+2, column=2)
    status = tk.StringVar(value="Allow 16 GiB free space. Internet required for Raspberry Pi files.")
    ttk.Label(panel, textvariable=status, wraplength=500).grid(row=7, columnspan=3, pady=12)
    media = tk.StringVar(value="eMMC")
    cow = tk.BooleanVar(value=False)
    ttk.Label(panel, text="Target").grid(row=9, column=0, sticky="w")
    ttk.Combobox(panel, textvariable=media, values=("eMMC","SD","NVMe"),
                 state="readonly", width=10).grid(row=9, column=1, sticky="w", padx=8, pady=10)
    ttk.Checkbutton(panel, text="Diagnostics only • discard writes on restart (COW)",
                    variable=cow).grid(row=10, columnspan=3, sticky="w")
    events = queue.Queue()

    def worker(args):
        try:
            with subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                  text=True, errors="replace") as process:
                for line in process.stdout:
                    events.put(line.strip())
                events.put(process.wait())
        except OSError as exc:
            events.put(str(exc))
            events.put(1)

    def poll():
        while not events.empty():
            item = events.get()
            if isinstance(item, int):
                button.state(["!disabled"])
                bar.stop()
                if not item:
                    status.set("Image created. Keep the file private.")
                else:
                    messagebox.showerror("Image creation failed", status.get())
                return
            if item:
                status.set(item)
        root.after(100, poll)

    def build():
        if not all(p.get().strip() for p in paths):
            messagebox.showwarning("Missing input", "Choose all five files.")
            return
        args = [sys.executable, "-Bu", str(Path(__file__).with_name("mkcard.py")), "--iso", paths[0].get()]
        args.extend(["--storage", media.get().lower()])
        if cow.get():
            args.append("--cow")
        for p in paths[1:4]:
            args.extend(["--update", p.get()])
        args.extend(["--output", paths[4].get()])
        button.state(["disabled"])
        status.set("Checking files and preparing the system…")
        bar.start()
        threading.Thread(target=worker, args=(args,), daemon=True).start()
        poll()

    bar = ttk.Progressbar(panel, mode="indeterminate")
    bar.grid(row=8, columnspan=2, sticky="ew")
    button = ttk.Button(panel, text="Build image", command=build)
    button.grid(row=8, column=2)
    root.protocol("WM_DELETE_WINDOW", lambda: root.destroy() if button.instate(["!disabled"])
                  else messagebox.showinfo("Building", "Please wait for completion."))
    root.mainloop()


if __name__ == "__main__":
    main()
