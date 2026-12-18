"""Refresh the fixed AshenMCP module set between requests in dependency order."""
from pathlib import Path
import sys
from types import ModuleType


class ModuleSet:
    def __init__(self, report, editor=False):
        self.report = report
        self.names = ["ashen_spec", "ashen_commands"]
        if editor:
            self.names.extend(["ashen_blueprints", "ashen_graphs", "ashen_replication",
                               "ashen_special_graphs", "ashen_widgets", "ashen_inputs", "ashen_data", "ashen_effects",
                               "ashen_gameplay", "ashen_editor"])
        self.paths = {name: Path(__file__).with_name(name + ".py") for name in self.names}
        self.active = None
        self.failed = None
        self.error = None

    def refresh(self):
        sources = None
        try:
            sources = {name: path.read_bytes() for name, path in self.paths.items()}
            if sources == self.active:
                self.failed = self.error = None
                return
            if sources == self.failed:
                return
            code = {name: compile(data, str(self.paths[name]), "exec")
                    for name, data in sources.items()}
            self.install(code)
        except Exception as exc:
            if self.active is None:
                raise
            message = f"{type(exc).__name__}: {exc}"
            if self.error != message:
                self.report("Keeping previous modules: " + message)
            self.failed, self.error = sources, message
            return
        if self.active is not None:
            changed = [name for name in self.names if sources[name] != self.active[name]]
            self.report("Reloaded " + ", ".join(changed))
        self.active = sources
        self.failed = self.error = None

    def install(self, code):
        previous = {name: sys.modules.get(name) for name in self.names}
        try:
            for name in self.names:
                module = ModuleType(name)
                module.__file__ = str(self.paths[name])
                if name == "ashen_editor" and previous[name] is not None:
                    module.PREVIEW_IDS = previous[name].PREVIEW_IDS
                sys.modules[name] = module
                exec(code[name], module.__dict__)
                required = ("spec", "validate") if name in ("ashen_spec", "ashen_commands") else ("execute",)
                for attr in required:
                    if not callable(getattr(module, attr, None)):
                        raise ValueError(f"Missing {name}.{attr}")
            for name, field in (("ashen_commands", "COMMANDS"), ("ashen_spec", "SPECS")):
                module = sys.modules[name]
                for tool in getattr(module, field):
                    module.spec(tool)
        except BaseException:
            for name, old in previous.items():
                if old is None:
                    sys.modules.pop(name, None)
                else:
                    sys.modules[name] = old
            raise
