# Registers the 68000 SingleStepTests run (needs rom_test() from
# RomTests.cmake, so include this file after it).
#
# tests/fetch_roms.sh downloads the suite and decodes it to JSON. Address-error
# cases are skipped by the runner (the core raises the exception, but its stack
# frame is not bit-exact); everything else must match registers, memory and
# flags. CHK trap cycle counts are reported but not enforced.
rom_test(m68000.singlestep m68000_sst m68000/v1)
if(TEST m68000.singlestep)
  set_tests_properties(m68000.singlestep PROPERTIES TIMEOUT 900)
endif()
