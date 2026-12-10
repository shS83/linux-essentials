"""Clipvault: Qt system-tray clipboard viewer.

Requires existing local modules:
    security.py: is_secret(text) -> bool
    syntax.py: detect_syntax(text), sanitize_terminal(text)
    database.py: save_clipboard(text) -> int, get_history(limit) -> rows
"""

import hashlib
from datetime import datetime

from PySide6.QtCore import Qt
from PySide6.QtGui import QAction
from PySide6.QtWidgets import (
    QApplication,
    QListWidget,
    QListWidgetItem,
    QMainWindow,
    QMenu,
    QSplitter,
    QStyle,
    QSystemTrayIcon,
    QTextEdit,
)
from pygments import highlight
from pygments.formatters import HtmlFormatter

from database import get_history, save_clipboard
from security import is_secret
from syntax import detect_syntax, sanitize_terminal


MAX_CONTENT_LENGTH = 100_000
MAX_VISIBLE_ENTRIES = 100


class ClipvaultWindow(QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("Clipvault")
        self.resize(940, 580)
        self.last_digest = None
        self.paused = False

        self.entries = QListWidget()
        self.entries.setMinimumWidth(260)
        self.entries.currentItemChanged.connect(self.show_entry)

        self.preview = QTextEdit()
        self.preview.setReadOnly(True)
        self.preview.setStyleSheet("background-color: #1c1f26; color: #eeffff;")

        splitter = QSplitter(Qt.Orientation.Horizontal)
        splitter.addWidget(self.entries)
        splitter.addWidget(self.preview)
        splitter.setStretchFactor(1, 1)
        self.setCentralWidget(splitter)
        self.statusBar().showMessage("Leikepöydän seuranta käytössä")

        self.tray_available = QSystemTrayIcon.isSystemTrayAvailable()
        if self.tray_available:
            self.configure_tray()

        # Existing history is shown, but the clipboard is only monitored
        # from this point on (no capture of initial clipboard contents).
        self.load_history()
        self.clipboard = QApplication.clipboard()
        self.clipboard.dataChanged.connect(self.on_clipboard_changed)

    def configure_tray(self):
        icon = self.style().standardIcon(QStyle.StandardPixmap.SP_FileIcon)
        self.setWindowIcon(icon)
        self.tray = QSystemTrayIcon(icon, self)
        self.tray.setToolTip("Clipvault")

        self.tray_menu = QMenu(self)
        show_action = QAction("Avaa Clipvault", self)
        show_action.triggered.connect(self.restore_window)
        self.tray_menu.addAction(show_action)

        self.pause_action = QAction("Keskeytä seuranta", self)
        self.pause_action.setCheckable(True)
        self.pause_action.toggled.connect(self.set_paused)
        self.tray_menu.addAction(self.pause_action)

        self.tray_menu.addSeparator()
        quit_action = QAction("Lopeta", self)
        quit_action.triggered.connect(QApplication.instance().quit)
        self.tray_menu.addAction(quit_action)

        self.tray.setContextMenu(self.tray_menu)
        self.tray.activated.connect(self.on_tray_activated)
        self.tray.show()

    def load_history(self):
        try:
            rows = get_history(MAX_VISIBLE_ENTRIES)
        except Exception as exc:
            self.statusBar().showMessage(
                f"PostgreSQL-historian luku epäonnistui: {type(exc).__name__}"
            )
            return

        for entry_id, content, created_at in reversed(rows):
            if isinstance(created_at, datetime):
                timestamp = created_at.astimezone().strftime("%H:%M:%S")
            else:
                timestamp = "--:--:--"
            self.add_entry(entry_id, content, timestamp, select=False)

        if self.entries.count():
            self.entries.setCurrentRow(0)

    def add_entry(self, entry_id: int, content: str, stamp: str, select=True):
        first_line = content.strip().splitlines()[0] if content.strip() else ""
        summary = first_line[:65].replace("\t", " ")
        item = QListWidgetItem(f"{stamp}  ·  #{entry_id}  {summary}")
        item.setData(Qt.ItemDataRole.UserRole, content)
        self.entries.insertItem(0, item)
        while self.entries.count() > MAX_VISIBLE_ENTRIES:
            self.entries.takeItem(self.entries.count() - 1)
        if select:
            self.entries.setCurrentItem(item)

    def show_entry(self, current, _previous):
        if current is None:
            self.preview.clear()
            return
        content = current.data(Qt.ItemDataRole.UserRole)
        safe_text = sanitize_terminal(content)
        lexer = detect_syntax(safe_text)
        colored_html = highlight(
            safe_text,
            lexer,
            HtmlFormatter(style="material", noclasses=True, nowrap=True),
        )
        # Pygments escapes source text into HTML before coloring it.
        self.preview.setHtml(
            '<html><body style="background-color:#1c1f26;color:#eeffff;">'
            '<pre style="white-space:pre-wrap;font-family:monospace;">'
            + colored_html
            + "</pre></body></html>"
        )

    def on_clipboard_changed(self):
        if self.paused:
            return

        mime_data = self.clipboard.mimeData()
        if mime_data is None or not mime_data.hasText():
            return
        content = self.clipboard.text()
        if not content.strip() or len(content) > MAX_CONTENT_LENGTH:
            return

        digest = hashlib.sha256(content.encode("utf-8")).digest()
        if digest == self.last_digest:
            return
        self.last_digest = digest

        if is_secret(content):
            self.statusBar().showMessage("Mahdollinen salaisuus ohitettu", 5000)
            return

        try:
            entry_id = save_clipboard(content)
        except Exception as exc:
            # Never put clipboard contents into error messages.
            self.statusBar().showMessage(
                f"PostgreSQL-tallennus epäonnistui: {type(exc).__name__}", 5000
            )
            return

        self.add_entry(entry_id, content, datetime.now().strftime("%H:%M:%S"))
        self.statusBar().showMessage(f"Tallennettu #{entry_id}", 3000)

    def set_paused(self, paused):
        self.paused = paused
        self.statusBar().showMessage(
            "Seuranta keskeytetty" if paused else "Leikepöydän seuranta käytössä"
        )

    def restore_window(self):
        self.showNormal()
        self.raise_()
        self.activateWindow()

    def on_tray_activated(self, reason):
        if reason == QSystemTrayIcon.ActivationReason.Trigger:
            if self.isVisible():
                self.hide()
            else:
                self.restore_window()

    def closeEvent(self, event):
        if self.tray_available:
            event.ignore()
            self.hide()
        else:
            event.accept()


def main():
    app = QApplication([])
    app.setApplicationName("Clipvault")
    app.setQuitOnLastWindowClosed(not QSystemTrayIcon.isSystemTrayAvailable())
    window = ClipvaultWindow()
    window.show()
    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
