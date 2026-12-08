"""Secure OS credential storage for optional artwork providers.

Provider secrets never enter SQLite, QSettings, source files, or log messages.
Only operating-system credential stores are accepted; keyring's plaintext and
file-backed fallback packages are deliberately rejected.
"""

SERVICE = "KiddOS Media Manager"
_SECURE_BACKEND_PREFIXES = (
    "keyring.backends.SecretService",
    "keyring.backends.kwallet",
    "keyring.backends.Windows",
    "keyring.backends.macOS",
)


class CredentialStore:
    def __init__(self, keyring_module=None):
        if keyring_module is None:
            try:
                import keyring as keyring_module
            except ImportError:
                keyring_module = None
        self.keyring = keyring_module

    def _backend(self):
        if self.keyring is None:
            raise RuntimeError("Secure credential storage is unavailable. Install the desktop dependencies and enable your operating-system keyring.")
        backend = self.keyring.get_keyring()
        module = type(backend).__module__
        if not any(module == prefix or module.startswith(prefix + ".")
                   for prefix in _SECURE_BACKEND_PREFIXES):
            raise RuntimeError("KiddOS cannot use the current credential store because it is not an operating-system keyring. Enable Secret Service, KDE Wallet, Windows Credential Manager, or macOS Keychain.")
        return backend

    def available(self):
        try:
            self._backend()
            return True
        except (RuntimeError, OSError):
            return False

    def get(self, name):
        backend = self._backend()
        try:
            return backend.get_password(SERVICE, name)
        except Exception as error:
            raise RuntimeError("KiddOS could not read the saved credential from your operating-system keyring.") from error

    def set(self, name, value):
        backend = self._backend()
        try:
            if value:
                backend.set_password(SERVICE, name, value)
            else:
                try:
                    backend.delete_password(SERVICE, name)
                except self.keyring.errors.PasswordDeleteError:
                    pass
        except RuntimeError:
            raise
        except Exception as error:
            raise RuntimeError("KiddOS could not save credentials to your operating-system keyring.") from error
