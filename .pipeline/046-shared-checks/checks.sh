# The checks of ticket 046, read by tools/checks.sh.
SCOPE=(tools/{checks,lanes-container,host-lane,big-endian-lane,ps3-emulator-lane}.sh tests/tools/{run,checks_test,lanes_test}.sh
  .pipeline/templates/checks.sh AGENTS.md .pipeline/README.md docs/{switch-toolchain,cross-toolchains}.md)
# One package of each kind: a PSL1GHT program and a translated one.
PACKAGES=('hello:HBKR00010:Hello PS3' 'nxhello:HBKR00025:Switch Hello')

ticket_before() {
  local f
  for f in tools/{checks,lanes-container,host-lane,big-endian-lane,ps3-emulator-lane}.sh tests/tools/*.sh .pipeline/templates/checks.sh; do
    bash -n "$f" || bad "$f does not parse"
  done
  grep -q 'tools/lanes-container.sh --whole' AGENTS.md || bad "AGENTS.md does not say how to run the checks"
}
ticket_after() {
  # Both test files ran, and none of their cases failed.
  grep -qE '^checks test: [1-9][0-9]* passed, 0 failed$' "$LOGS/tests-tools.log" || bad "checks_test.sh did not pass whole"
  grep -qE '^lanes test: 9 passed, 0 failed$' "$LOGS/tests-tools.log" || bad "lanes_test.sh did not pass its 9 cases"
}
