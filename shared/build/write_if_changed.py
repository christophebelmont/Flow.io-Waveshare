"""Write generated text without touching unchanged files or timestamps."""
from contextlib import contextmanager
from io import StringIO

@contextmanager
def generated_text_writer(path):
    buffer = StringIO()
    yield buffer
    content = buffer.getvalue()
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.is_file() or path.read_text(encoding="utf-8") != content:
        path.write_text(content, encoding="utf-8")

def write_text_if_changed(path, content):
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.is_file() or path.read_text(encoding="utf-8") != content:
        path.write_text(content, encoding="utf-8")
