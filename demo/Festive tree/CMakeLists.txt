cmake_minimum_required(VERSION 3.16)
project(festive_tree)

find_package(BioDynaMo REQUIRED)
include(${BIODYNAMO_USE_FILE})

bdm_add_executable(festive_tree
  HEADERS src/festive_simulation.h
  SOURCES src/festive_simulation.cc
  LIBRARIES biodynamo
)
