# The checks of ticket 064, read by tools/checks.sh, which runs the lanes and the common checks.
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 064-busy-mac'

SCOPE=(tools/{checks,host-lane,ps3-emulator-lane,rpcs3-run}.sh tests/tools/{checks,lanes}_test.sh AGENTS.md docs/rpcs3.md)
REMOVED_TESTS=()
NO_EXPECTED=()
CHANGED_EXPECTED=()
PACKAGES=()
# The lane's script and RPCS3's changed, no program: the lane's own test is enough.
PS3_TESTS=(lane_selftest)

ticket_before() { return 0; }
ticket_after() { # the lane says how long the emulator ran
  grep -qxE 'time: [0-9]+ s of 300 s' "$LOGS/ps3-emulator.lane_selftest.log" || bad "the lane does not print the time of a test"
}
