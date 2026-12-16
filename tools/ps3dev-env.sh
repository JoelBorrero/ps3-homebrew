# Source this file (do not run it) after tools/ps3dev-setup.sh:   source tools/ps3dev-env.sh
# Sets PS3DEV, PSL1GHT, PATH and LD_LIBRARY_PATH for the install under $PS3DEV_PREFIX (default /opt).
# PSL1GHT is the SDK itself: its bundled PSL1GHT headers, libraries and rules. Safe under `set -u`.
PS3DEV_PREFIX=${PS3DEV_PREFIX:-/opt}
export PS3DEV_PREFIX
export PS3DEV="$PS3DEV_PREFIX/ps3dev"
export PSL1GHT="$PS3DEV"
export PATH="$PS3DEV/bin:$PS3DEV/ppu/bin:$PS3DEV/spu/bin:$PS3DEV_PREFIX/cg/usr/bin:$PATH"
export LD_LIBRARY_PATH="$PS3DEV_PREFIX/cg/usr/lib64${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
