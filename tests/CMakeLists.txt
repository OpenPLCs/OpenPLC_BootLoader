# Host-side tests for the bootloader: the real IAPServer/*.c plus stubs, built
# with the PC's own compiler, and two static checks over this repo's sources.
#
# A standalone project: configure this directory directly (cmake -S tests),
# never add_subdirectory() it from the top-level CMakeLists.txt, which forces
# arm-none-eabi-gcc. How to run: tests/README.md.
cmake_minimum_required(VERSION 3.20)
project(boot_host_tests C)

set(BOOT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." CACHE PATH "bootloader repo root")
set(IAP "${BOOT_ROOT}/IAPServer")
if(NOT EXISTS "${IAP}/owner_slot.c")
  message(FATAL_ERROR "Not the bootloader repo: ${BOOT_ROOT}")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra -O0 -g)

enable_testing()
set(RUN_STEPS "${CMAKE_CURRENT_SOURCE_DIR}/run_steps.cmake")

# One ctest entry = one ordered run of the binary, each step a fresh process, in
# a private working directory: the harnesses keep scratch files in the current
# directory, and ctest -j must not make two entries share them.
# STEPS: steps separated by "|", arguments within a step by ",".
function(add_steps_test name exe steps)
  set(wd "${CMAKE_CURRENT_BINARY_DIR}/work/${name}")
  file(MAKE_DIRECTORY "${wd}")
  add_test(NAME ${name}
           COMMAND ${CMAKE_COMMAND} -DEXE=$<TARGET_FILE:${exe}> "-DSTEPS=${steps}" -P ${RUN_STEPS}
           WORKING_DIRECTORY "${wd}")
endfunction()

# --- T1-16: certificate / auth core -------------------------------------------
add_executable(iap_hosttest
  bootloader_unit/stubs/hal_stub.c
  bootloader_unit/stubs/bootloader_state_stub.c
  bootloader_unit/stubs/owner_slot_stub.c
  ${IAP}/sha256.c ${IAP}/iap_keyderive.c ${IAP}/iap_cert.c ${IAP}/fw_verify.c
  ${IAP}/uecc/uECC.c ${IAP}/iap_auth.c ${IAP}/net_rand.c
  bootloader_unit/test_main.c)
target_include_directories(iap_hosttest PRIVATE bootloader_unit bootloader_unit/stubs ${IAP})
add_test(NAME T1-16 COMMAND iap_hosttest)

# --- owner area: one entry per phase group, named after its case --------------
add_executable(owner_capacity_test
  owner_capacity/stubs/fake_owner_flash.c
  owner_capacity/stubs/reclaim_stub.c
  common_stubs/iap_keyderive_stub.c
  ${IAP}/owner_slot.c ${IAP}/sha256.c ${IAP}/fw_verify.c ${IAP}/uecc/uECC.c
  owner_capacity/test_main.c)
target_include_directories(owner_capacity_test PRIVATE
  owner_capacity/stubs common_stubs ${IAP} ${IAP}/uecc)
target_compile_options(owner_capacity_test PRIVATE
  -include ${CMAKE_CURRENT_SOURCE_DIR}/owner_capacity/stubs/fake_owner_flash.h)
# case : phases run in order (a later phase reads what the earlier one left)
foreach(entry
    "T2-22-T2-23:capacity"
    "T1-33:compact|compact-verify"
    "T2-24:wipe|wipe-verify"
    "T2-27:self-revoke"
    "T2-31:no-root"
    "T2-32:reset"
    "T2-33:rotate")
  string(REPLACE ":" ";" parts "${entry}")
  list(GET parts 0 case)
  list(GET parts 1 phases)
  add_steps_test(${case} owner_capacity_test "${phases}")
endforeach()

# --- T2-34: sector-15 reclaim under power cuts --------------------------------
add_executable(sector15_reclaim_test
  sector15_reclaim/stubs/fake_flash.c
  common_stubs/iap_keyderive_stub.c
  ${IAP}/bootloader_state.c ${IAP}/bkp_stash.c ${IAP}/owner_slot.c
  ${IAP}/sha256.c ${IAP}/fw_verify.c ${IAP}/uecc/uECC.c
  sector15_reclaim/test_main.c)
target_include_directories(sector15_reclaim_test PRIVATE
  sector15_reclaim/stubs common_stubs ${IAP} ${IAP}/uecc)
target_compile_options(sector15_reclaim_test PRIVATE
  -include ${CMAKE_CURRENT_SOURCE_DIR}/sector15_reclaim/stubs/host_s15.h)

# The reclaim has 7 flash operations; a cut lands before each, or after the last.
set(RECLAIM_OPS 7)
add_steps_test(T2-34.fresh  sector15_reclaim_test "fresh")
add_steps_test(T2-34.legacy sector15_reclaim_test "legacy")
foreach(k RANGE 0 ${RECLAIM_OPS})
  # A cut between the erase and the calibration write leaves no calibration.
  if(k EQUAL 1)
    set(calib 0)
  else()
    set(calib 1)
  endif()
  add_steps_test(T2-34.cut${k}.intact sector15_reclaim_test "cut,${k}|boot,1,${calib}")
  if(k LESS ${RECLAIM_OPS})
    # Before the erase nothing was lost, so the root survives without the copy.
    if(k EQUAL 0)
      set(root 1)
    else()
      set(root 0)
    endif()
    foreach(how battery-dead corrupt)
      add_steps_test(T2-34.cut${k}.${how} sector15_reclaim_test "cut,${k}|${how}|boot,${root},${calib}")
    endforeach()
  endif()
endforeach()

# --- static checks over this repo's sources -----------------------------------
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
  add_test(NAME P16 COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/checks/check_icache_is_restored.py)
  add_test(NAME P17 COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/checks/check_cproject_ld.py)
else()
  message(WARNING "No Python 3 found: P16 and P17 are not registered")
endif()

# --- T1-36: every output at 0 from the first bootloader statement (decision 81)
# Once per KNX TX circuit (IAPServer/knx_tx_level.h): KNX_TX idles low on the
# released one, high on the one under test (KNX_TX_IDLE_HIGH=1).
add_executable(safe_outputs_test ${IAP}/safe_outputs.c safe_outputs/test_main.c)
target_include_directories(safe_outputs_test PRIVATE safe_outputs/stubs ${IAP})
add_test(NAME T1-36 COMMAND safe_outputs_test)
add_executable(safe_outputs_test_txhigh ${IAP}/safe_outputs.c safe_outputs/test_main.c)
target_include_directories(safe_outputs_test_txhigh PRIVATE safe_outputs/stubs ${IAP})
target_compile_definitions(safe_outputs_test_txhigh PRIVATE KNX_TX_IDLE_HIGH=1)
add_test(NAME T1-36.txhigh COMMAND safe_outputs_test_txhigh)

# --- T4-06: the fixture's AO buffer off at 0, on otherwise (decision 152) ------
set(TC_COMMON "${BOOT_ROOT}/TestCase/common")
add_executable(port_dac_test port_dac/stubs/fake_dac.c ${TC_COMMON}/port_dac.c port_dac/test_main.c)
# stubs first: their main.h stands in for the project's. PORTTOOL_HOST_TEST skips
# the HAL guard, which mingw's own <adc.h> would trip (testcase_hal_guard.h).
target_include_directories(port_dac_test PRIVATE port_dac/stubs ${TC_COMMON})
target_compile_definitions(port_dac_test PRIVATE PORTTOOL_HOST_TEST)
add_test(NAME T4-06 COMMAND port_dac_test)

# --- T4-12: the fixture's KNX bit engine and frame layer ----------------------
# The real knx_test.c against a 1 us model of TIM12's PWM and TIM1's capture,
# once per KNX TX circuit (knx_tx_level.h): T4-12 the released one (idle low),
# T4-12.txhigh the one under test (idle high), and that one again with the
# blocking send (KNX_TX_BLOCKING=1).
foreach(variant "T4-12:knx_tp1_test:" "T4-12.txhigh:knx_tp1_test_txhigh:KNX_TX_IDLE_HIGH=1"
                "T4-12.txhigh-blocking:knx_tp1_test_txhigh_blk:KNX_TX_IDLE_HIGH=1,KNX_TX_BLOCKING=1")
  string(REPLACE ":" ";" parts "${variant}")
  list(GET parts 0 case)
  list(GET parts 1 exe)
  list(LENGTH parts nparts)
  add_executable(${exe} ${BOOT_ROOT}/TestCase/KNX/knx_test.c knx_tp1/test_main.c)
  target_include_directories(${exe} PRIVATE knx_tp1/stubs ${BOOT_ROOT}/TestCase/KNX ${IAP})
  target_compile_options(${exe} PRIVATE -Wno-unused-function)
  if(nparts GREATER 2)
    list(GET parts 2 defs)
    if(NOT defs STREQUAL "")
      string(REPLACE "," ";" defs "${defs}")
      target_compile_definitions(${exe} PRIVATE ${defs})
    endif()
  endif()
  add_test(NAME ${case} COMMAND ${exe})
endforeach()

# The last fault stop in SRAM4 (decision 208): the real boot_fault.c over an array.
add_executable(boot_fault_test ${IAP}/boot_fault.c boot_fault/test_main.c)
target_include_directories(boot_fault_test PRIVATE ${IAP})
target_compile_definitions(boot_fault_test PRIVATE BOOT_FAULT_HOST_TEST)
target_compile_options(boot_fault_test PRIVATE
  -include ${CMAKE_CURRENT_SOURCE_DIR}/boot_fault/host_area.h)
add_test(NAME T1-40 COMMAND boot_fault_test)

# --- the dated result file (OpenPLC_Test's selfcheck format) -------------------
# ctest reads CTestCustom.cmake from the build tree and runs these two commands
# before and after the tests: every ctest run leaves
# <repo>/Output/selfcheck/<YYYYMMDD-HHMMSS>.json (gitignored, last 30 kept),
# which the docs' status check P7 reads. write_result.cmake says what is in it.
find_package(Git QUIET)
set(_wr "\\\"${CMAKE_COMMAND}\\\" \\\"-DBIN=${CMAKE_BINARY_DIR}\\\" \\\"-DBOOT_ROOT=${BOOT_ROOT}\\\" \\\"-DGIT=${GIT_EXECUTABLE}\\\"")
set(_ws "-P \\\"${CMAKE_CURRENT_SOURCE_DIR}/write_result.cmake\\\"")
file(WRITE "${CMAKE_BINARY_DIR}/CTestCustom.cmake"
  "set(CTEST_CUSTOM_PRE_TEST \"${_wr} -DPHASE=start ${_ws}\")\n"
  "set(CTEST_CUSTOM_POST_TEST \"${_wr} -DPHASE=end ${_ws}\")\n")
