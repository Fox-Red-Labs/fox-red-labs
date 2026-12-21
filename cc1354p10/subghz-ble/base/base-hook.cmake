# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, rupolom
# Passed to ot-ti's configure as CMAKE_PROJECT_ot-cc13x2-cc26x2_INCLUDE. It runs
# right after ot-ti's project() call and defers base-targets.cmake to the end of
# ot-ti's top-level CMakeLists.txt, when all of ot-ti's targets exist. This adds
# the base-case image to an ot-ti build without editing the ot-ti checkout.
if(NOT SUBG_BASE_HOOKED)
    set(SUBG_BASE_HOOKED 1)
    cmake_language(DEFER DIRECTORY ${CMAKE_SOURCE_DIR} CALL include ${SUBG_BASE_DIR}/base/base-targets.cmake)
endif()
