#!/usr/bin/env python3
"""
SQLite Crash DB Viewer

Usage:
    python db_viewer.py [path/to/crash_analysis.db]

If no path is provided, the script will look for:
    crash_analyzer_project/dashboard/../analyzer_output/crash_analysis.db
"""

import os
import sqlite3
import sys
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

DEFAULT_DB = os.path.join(os.path.dirname(__file__), "..", "analyzer_output", "crash_analysis.db")
DEFAULT_DB = os.path.normpath(DEFAULT_DB)

SCHEMA_COLUMNS = [
    "id",
    "timestamp",
    "fault_type",
    "file",
    "line",
    "cpu_usage",
    "mem_usage",
    "probable_cause",
    "severity",
    "solution_hint",
    "confidence",
    "backtrace",
    "proposed_solution",
    "ml_prediction",
]


class CrashDbViewer(tk.Tk):
    def __init__(self, db_path):
        super().__init__()
        self.title("Crash DB Viewer")
        self.geometry("1200x600")
        self.db_path = db_path

        self.create_widgets()
        self.load_database(self.db_path)

    def create_widgets(self):
        toolbar = ttk.Frame(self)
        toolbar.pack(fill=tk.X, padx=8, pady=6)

        self.db_label = ttk.Label(toolbar, text=f"DB: {self.db_path}")
        self.db_label.pack(side=tk.LEFT, padx=(0, 12))

        open_button = ttk.Button(toolbar, text="Open DB...", command=self.choose_database)
        open_button.pack(side=tk.LEFT)

        refresh_button = ttk.Button(toolbar, text="Refresh", command=self.refresh)
        refresh_button.pack(side=tk.LEFT, padx=(8, 0))

        self.status_label = ttk.Label(toolbar, text="Ready")
        self.status_label.pack(side=tk.RIGHT)

        columns = [c for c in SCHEMA_COLUMNS if c != "backtrace"]
        self.tree = ttk.Treeview(self, columns=columns, show="headings")
        for col in columns:
            self.tree.heading(col, text=col.replace("_", " ").title())
            self.tree.column(col, width=120, anchor=tk.W)

        self.tree.column("timestamp", width=180)
        self.tree.column("probable_cause", width=220)
        self.tree.column("solution_hint", width=220)
        self.tree.column("proposed_solution", width=220)

        vsb = ttk.Scrollbar(self, orient="vertical", command=self.tree.yview)
        hsb = ttk.Scrollbar(self, orient="horizontal", command=self.tree.xview)
        self.tree.configure(yscrollcommand=vsb.set, xscrollcommand=hsb.set)

        self.tree.pack(fill=tk.BOTH, expand=True, side=tk.LEFT)
        vsb.pack(fill=tk.Y, side=tk.RIGHT)
        hsb.pack(fill=tk.X, side=tk.BOTTOM)

        self.detail_frame = ttk.LabelFrame(self, text="Backtrace / Details")
        self.detail_frame.pack(fill=tk.BOTH, expand=False, padx=8, pady=6)
        self.detail_text = tk.Text(self.detail_frame, height=10, wrap=tk.WORD)
        self.detail_text.pack(fill=tk.BOTH, expand=True)

        self.tree.bind("<<TreeviewSelect>>", self.on_row_select)

    def choose_database(self):
        selected = filedialog.askopenfilename(
            title="Select SQLite database",
            filetypes=[("SQLite DB", "*.db *.sqlite *.sqlite3"), ("All files", "*")],
        )
        if selected:
            self.db_path = selected
            self.db_label.config(text=f"DB: {self.db_path}")
            self.load_database(self.db_path)

    def refresh(self):
        self.load_database(self.db_path)

    def load_database(self, db_path):
        self.clear_table()
        if not os.path.exists(db_path):
            messagebox.showwarning("Database not found", f"Database file not found:\n{db_path}")
            self.status_label.config(text="Database not found")
            return

        try:
            conn = sqlite3.connect(db_path)
            cursor = conn.cursor()
            cursor.execute("SELECT name FROM sqlite_master WHERE type='table' AND name='crash_records';")
            table_exists = cursor.fetchone() is not None
            if not table_exists:
                messagebox.showinfo("No crash_records", "The database does not contain a crash_records table.")
                self.status_label.config(text="Table crash_records not found")
                conn.close()
                return

            cursor.execute("PRAGMA table_info(crash_records);")
            table_info = cursor.fetchall()
            if not table_info:
                raise RuntimeError("Unable to read crash_records schema.")

            column_names = [row[1] for row in table_info]
            query_columns = [c for c in SCHEMA_COLUMNS if c in column_names]
            query = f"SELECT {', '.join(query_columns)} FROM crash_records ORDER BY id DESC"
            cursor.execute(query)
            rows = cursor.fetchall()
            conn.close()

            if not rows:
                self.status_label.config(text="No rows found in crash_records")
                return

            for row in rows:
                row_dict = dict(zip(query_columns, row))
                values = [row_dict.get(col, "") for col in [c for c in SCHEMA_COLUMNS if c != "backtrace"]]
                self.tree.insert("", tk.END, values=values, tags=(str(row_dict.get("id", "")),))

            self.status_label.config(text=f"Loaded {len(rows)} rows")

        except Exception as exc:
            messagebox.showerror("Load failed", str(exc))
            self.status_label.config(text="Load error")

    def clear_table(self):
        for item in self.tree.get_children():
            self.tree.delete(item)
        self.detail_text.delete("1.0", tk.END)

    def on_row_select(self, event):
        selected = self.tree.selection()
        if not selected:
            return
        item = self.tree.item(selected[0])
        values = item.get("values", [])
        row_id = values[0] if values else None
        self.show_backtrace(row_id)

    def show_backtrace(self, row_id):
        if row_id is None:
            return
        try:
            conn = sqlite3.connect(self.db_path)
            cursor = conn.cursor()
            cursor.execute("SELECT backtrace FROM crash_records WHERE id = ?", (row_id,))
            row = cursor.fetchone()
            conn.close()
            backtrace = row[0] if row and row[0] is not None else "(No backtrace stored)"
            self.detail_text.delete("1.0", tk.END)
            self.detail_text.insert(tk.END, backtrace)
        except Exception as exc:
            self.detail_text.delete("1.0", tk.END)
            self.detail_text.insert(tk.END, f"Error reading backtrace: {exc}")


def main():
    db_path = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_DB
    app = CrashDbViewer(db_path)
    app.mainloop()


if __name__ == "__main__":
    main()
