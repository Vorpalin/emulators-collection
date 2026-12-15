# Registers the 68000 SingleStepTests run (needs rom_test() from
# RomTests.cmake, so include this file after it).
#
# This exhaustive instruction suite is part of the slow lane: it runs on main
# pushes and scheduled sanitizer runs, not on every pull request.
rom_test(m68000.singlestep m68000_sst m68000/v1)
if(TEST m68000.singlestep)
  set_tests_properties(m68000.singlestep PROPERTIES
    TIMEOUT 900
    LABELS slow
  )
endif()
