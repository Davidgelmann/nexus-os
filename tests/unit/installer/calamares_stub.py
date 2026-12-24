"""Stands in for the libcalamares module, which exists only inside Calamares."""

import importlib.util
import pathlib
import sys
import types

ROOT = pathlib.Path(__file__).resolve().parents[3]
INSTALLER = ROOT / "installer"


class Storage(dict):
    def value(self, key):
        return self.get(key)


def load_job(name, storage, configuration):
    """Imports an installer job with a fake libcalamares."""
    calls = []
    utils = types.SimpleNamespace(
        debug=lambda text: None,
        warning=lambda text: None,
        obscure=lambda text: "".join(chr(0x1001F - ord(c)) for c in text),
        target_env_call=lambda command: calls.append(command) or 0,
        target_env_process_output=lambda command: calls.append(command) or 0,
    )
    fake = types.ModuleType("libcalamares")
    fake.globalstorage = Storage(storage)
    fake.job = types.SimpleNamespace(
        configuration=configuration, setprogress=lambda part: None
    )
    fake.utils = utils
    sys.modules["libcalamares"] = fake

    path = INSTALLER / "modules" / name / "main.py"
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    module.calls = calls
    return module
