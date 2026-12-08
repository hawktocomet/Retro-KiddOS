"""Expected user-driven operation stops."""


class OperationCancelled(Exception):
    """Raised when a background operation reaches a safe cancellation point."""
