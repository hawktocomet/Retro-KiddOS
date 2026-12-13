"""Edit the ordered contents of a playlist or season."""
from PySide6.QtCore import Qt
from PySide6.QtWidgets import (
    QComboBox, QDialog, QDialogButtonBox, QHBoxLayout, QListWidget, QListWidgetItem,
    QPushButton, QVBoxLayout,
)


class OrderDialog(QDialog):
    def __init__(self, library, item, parent):
        super().__init__(parent)
        self.setWindowTitle(item["title"])
        self.resize(560, 450)
        self.members = QListWidget()
        self.available = QComboBox()
        kind = "track" if item["kind"] == "playlist" else "episode"
        for row in library.items(kind):
            self.available.addItem(row["title"], row["id"])
        for row in library.members(item["id"]):
            self.append(row["title"], row["id"])
        layout = QVBoxLayout(self)
        layout.addWidget(self.members)
        insert = QHBoxLayout()
        insert.addWidget(self.available, 1)
        self.control(insert, "Add", self.add)
        layout.addLayout(insert)
        tools = QHBoxLayout()
        self.control(tools, "Move up", lambda: self.move(-1))
        self.control(tools, "Move down", lambda: self.move(1))
        self.control(tools, "Remove", self.remove)
        layout.addLayout(tools)
        actions = QDialogButtonBox(QDialogButtonBox.StandardButton.Save | QDialogButtonBox.StandardButton.Cancel)
        actions.accepted.connect(self.accept)
        actions.rejected.connect(self.reject)
        layout.addWidget(actions)

    def control(self, layout, title, operation):
        button = QPushButton(title)
        button.clicked.connect(operation)
        layout.addWidget(button)

    def append(self, title, item_id):
        row = QListWidgetItem(title)
        row.setData(Qt.ItemDataRole.UserRole, item_id)
        self.members.addItem(row)

    def add(self):
        item_id = self.available.currentData()
        if item_id is not None:
            self.append(self.available.currentText(), item_id)

    def remove(self):
        index = self.members.currentRow()
        if index >= 0:
            self.members.takeItem(index)

    def move(self, shift):
        index = self.members.currentRow()
        target = index + shift
        if index >= 0 and 0 <= target < self.members.count():
            self.members.insertItem(target, self.members.takeItem(index))
            self.members.setCurrentRow(target)

    def member_ids(self):
        return [self.members.item(i).data(Qt.ItemDataRole.UserRole) for i in range(self.members.count())]
