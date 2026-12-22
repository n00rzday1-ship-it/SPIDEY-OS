"""Generate a deterministic compressed companion resource on every build."""
Import("env")
from pathlib import Path
import gzip
root = Path(env.subst("$PROJECT_DIR"))
out = Path(env.subst("$BUILD_DIR")) / "generated"
out.mkdir(parents=True, exist_ok=True)
data = gzip.compress((root / "data" / "index.html").read_bytes(), compresslevel=9, mtime=0)
header = "#pragma once\n#include <Arduino.h>\nstatic const unsigned char COMPANION_HTML_GZ[] PROGMEM = {\n"
header += ",\n".join(",".join(str(b) for b in data[i:i+32]) for i in range(0,len(data),32))
header += "\n};\nstatic constexpr size_t COMPANION_HTML_GZ_LEN = sizeof(COMPANION_HTML_GZ);\n"
path = out / "companion_html.h"
if not path.exists() or path.read_text() != header: path.write_text(header)
env.Append(CPPPATH=[str(out)])
