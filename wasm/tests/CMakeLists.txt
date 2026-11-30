add_executable(turbowasm_module_test module_test.c)
if(TARGET TurboWasm::WASI)
  add_executable(turbowasm_wasi_fs_rename_flags_test wasi_fs_rename_flags_test.c)
  target_link_libraries(turbowasm_wasi_fs_rename_flags_test PRIVATE TurboWasm::WASI Salts::TinyTest)
  target_include_directories(turbowasm_wasi_fs_rename_flags_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_features(turbowasm_wasi_fs_rename_flags_test PRIVATE c_std_11)
  set_target_properties(turbowasm_wasi_fs_rename_flags_test PROPERTIES FOLDER "wasm/tests/wasi")
  add_test(NAME turbowasm_wasi_fs_rename_flags_test COMMAND turbowasm_wasi_fs_rename_flags_test)
endif()
target_link_libraries(turbowasm_module_test PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_module_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_module_test COMMAND turbowasm_module_test)

add_executable(turbowasm_artifact_envelope_test
  artifact_envelope_test.c)
target_link_libraries(turbowasm_artifact_envelope_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_artifact_envelope_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_artifact_envelope_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_artifact_envelope_test
         COMMAND turbowasm_artifact_envelope_test)

add_executable(turbowasm_artifact_restore_test
  artifact_restore_test.c)
target_link_libraries(turbowasm_artifact_restore_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_artifact_restore_test
  PRIVATE ${CMAKE_SOURCE_DIR}/wasm/src)
set_target_properties(turbowasm_artifact_restore_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_artifact_restore_test
         COMMAND turbowasm_artifact_restore_test)

if(TURBOWASM_ENABLE_COMPONENT)
  add_executable(turbowasm_component_host_task_test component_host_task_test.c)
  target_link_libraries(turbowasm_component_host_task_test PRIVATE TurboWasm::Component Salts::TinyTest)
  target_include_directories(turbowasm_component_host_task_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  set_target_properties(turbowasm_component_host_task_test PROPERTIES FOLDER "wasm/tests/component"
    C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
  add_test(NAME turbowasm_component_host_task_test COMMAND turbowasm_component_host_task_test)
  add_executable(turbowasm_component_async_options_test component_async_options_test.c)
  target_link_libraries(turbowasm_component_async_options_test PRIVATE TurboWasm::Component Salts::TinyTest)
  target_include_directories(turbowasm_component_async_options_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  set_target_properties(turbowasm_component_async_options_test PROPERTIES FOLDER "wasm/tests/component"
    C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
  add_test(NAME turbowasm_component_async_options_test COMMAND turbowasm_component_async_options_test)
  add_executable(turbowasm_component_host_arguments_test component_host_arguments_test.c)
  target_link_libraries(turbowasm_component_host_arguments_test PRIVATE TurboWasm::Component Salts::TinyTest)
  target_include_directories(turbowasm_component_host_arguments_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  set_target_properties(turbowasm_component_host_arguments_test PROPERTIES
    C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
  add_test(NAME turbowasm_component_host_arguments_test COMMAND turbowasm_component_host_arguments_test)
  add_executable(turbowasm_component_host_resources_test component_host_resources_test.c)
  target_link_libraries(turbowasm_component_host_resources_test PRIVATE TurboWasm::Component Salts::TinyTest)
  set_target_properties(turbowasm_component_host_resources_test PROPERTIES
    C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
  add_test(NAME turbowasm_component_host_resources_test COMMAND turbowasm_component_host_resources_test)
  add_executable(turbowasm_component_host_values_test component_host_values_test.c)
  target_link_libraries(turbowasm_component_host_values_test PRIVATE TurboWasm::Component Salts::TinyTest)
  set_target_properties(turbowasm_component_host_values_test PROPERTIES
    C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
  add_test(NAME turbowasm_component_host_values_test COMMAND turbowasm_component_host_values_test)
  add_executable(turbowasm_component_public_hardening_test
    component_public_hardening_test.c)
  target_link_libraries(turbowasm_component_public_hardening_test
    PRIVATE TurboWasm::Component)
  set_target_properties(turbowasm_component_public_hardening_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_component_public_hardening_test
           COMMAND turbowasm_component_public_hardening_test)
endif()

add_executable(turbowasm_component_nested_resource_test
  component_nested_resource_test.c)
target_link_libraries(turbowasm_component_nested_resource_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_component_nested_resource_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_nested_resource_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_nested_resource_test
         COMMAND turbowasm_component_nested_resource_test)

add_executable(turbowasm_component_resource_call_test
  component_resource_call_test.c)
target_link_libraries(turbowasm_component_resource_call_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_component_resource_call_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_resource_call_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_resource_call_test
         COMMAND turbowasm_component_resource_call_test)

add_executable(turbowasm_component_resource_test
  component_resource_test.c)
target_link_libraries(turbowasm_component_resource_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_component_resource_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_resource_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_resource_test
         COMMAND turbowasm_component_resource_test)

add_executable(turbowasm_component_instance_exec_test
  component_instance_exec_test.c)
target_link_libraries(turbowasm_component_instance_exec_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_component_instance_exec_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_instance_exec_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_instance_exec_test
         COMMAND turbowasm_component_instance_exec_test)

add_executable(turbowasm_component_resource_builtin_exec_test
  component_resource_builtin_exec_test.c)
target_link_libraries(turbowasm_component_resource_builtin_exec_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_component_resource_builtin_exec_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(
  turbowasm_component_resource_builtin_exec_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_resource_builtin_exec_test
         COMMAND turbowasm_component_resource_builtin_exec_test)

add_executable(turbowasm_component_exec_options_test
  component_exec_options_test.c)
target_link_libraries(turbowasm_component_exec_options_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_component_exec_options_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_exec_options_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_exec_options_test
         COMMAND turbowasm_component_exec_options_test)

add_executable(turbowasm_component_exec_test
  component_exec_test.c)
target_link_libraries(turbowasm_component_exec_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_component_exec_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_exec_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_exec_test
         COMMAND turbowasm_component_exec_test)

add_executable(turbowasm_component_multi_import_test
  component_multi_import_test.c)
target_link_libraries(turbowasm_component_multi_import_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_component_multi_import_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_multi_import_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_multi_import_test
         COMMAND turbowasm_component_multi_import_test)

add_executable(turbowasm_component_core_call_test
  component_core_call_test.c)
target_link_libraries(turbowasm_component_core_call_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_component_core_call_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_core_call_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_core_call_test
         COMMAND turbowasm_component_core_call_test)

add_executable(turbowasm_component_canonical_memory_test
  component_canonical_memory_test.c)
target_link_libraries(turbowasm_component_canonical_memory_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_component_canonical_memory_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_canonical_memory_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_canonical_memory_test
         COMMAND turbowasm_component_canonical_memory_test)

add_executable(turbowasm_component_canonical_test
  component_canonical_test.c)
target_link_libraries(turbowasm_component_canonical_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_component_canonical_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_canonical_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_canonical_test
         COMMAND turbowasm_component_canonical_test)

add_executable(turbowasm_component_binary_test
  component_binary_test.c)
target_link_libraries(turbowasm_component_binary_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_component_binary_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_binary_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_binary_test
         COMMAND turbowasm_component_binary_test)

add_executable(turbowasm_component_type_graph_test
  component_type_graph_test.c)
target_link_libraries(turbowasm_component_type_graph_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_component_type_graph_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_type_graph_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_type_graph_test
         COMMAND turbowasm_component_type_graph_test)

add_executable(turbowasm_component_async_type_test component_async_type_test.c)
target_link_libraries(turbowasm_component_async_type_test
  PRIVATE TurboWasm::Runtime Salts::TinyTest)
target_include_directories(turbowasm_component_async_type_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_async_type_test PROPERTIES
  C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_async_type_test
         COMMAND turbowasm_component_async_type_test)

if(TURBOWASM_ENABLE_COMPONENT)
  add_executable(turbowasm_component_async_binary_test component_async_binary_test.c)
  target_link_libraries(turbowasm_component_async_binary_test PRIVATE TurboWasm::Component Salts::TinyTest)
  target_include_directories(turbowasm_component_async_binary_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  set_target_properties(turbowasm_component_async_binary_test PROPERTIES
    C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
  add_test(NAME turbowasm_component_async_binary_test COMMAND turbowasm_component_async_binary_test)
endif()

add_executable(turbowasm_component_async_state_test component_async_state_test.c)
target_link_libraries(turbowasm_component_async_state_test
  PRIVATE TurboWasm::Runtime Salts::TinyTest)
target_include_directories(turbowasm_component_async_state_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_async_state_test PROPERTIES
  C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_async_state_test
         COMMAND turbowasm_component_async_state_test)

add_executable(turbowasm_component_task_test component_task_test.c)
target_link_libraries(turbowasm_component_task_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
target_include_directories(turbowasm_component_task_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_task_test PROPERTIES
  C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_task_test COMMAND turbowasm_component_task_test)

add_executable(turbowasm_component_async_call_test component_async_call_test.c)
target_link_libraries(turbowasm_component_async_call_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
target_include_directories(turbowasm_component_async_call_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_async_call_test PROPERTIES
  C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_async_call_test COMMAND turbowasm_component_async_call_test)

add_executable(turbowasm_component_async_exec_test component_async_exec_test.c)
target_link_libraries(turbowasm_component_async_exec_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
target_include_directories(turbowasm_component_async_exec_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_async_exec_test PROPERTIES
  C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF FOLDER "wasm/tests/component")
add_test(NAME turbowasm_component_async_exec_test COMMAND turbowasm_component_async_exec_test)

add_executable(turbowasm_component_async_lower_test component_async_lower_test.c)
target_link_libraries(turbowasm_component_async_lower_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
target_include_directories(turbowasm_component_async_lower_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_async_lower_test PROPERTIES
  C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF FOLDER "wasm/tests/component")
add_test(NAME turbowasm_component_async_lower_test COMMAND turbowasm_component_async_lower_test)

add_executable(turbowasm_component_type_view_test component_type_view_test.c)
target_link_libraries(turbowasm_component_type_view_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
target_include_directories(turbowasm_component_type_view_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_type_view_test PROPERTIES
  C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF FOLDER "wasm/tests/component")
add_test(NAME turbowasm_component_type_view_test COMMAND turbowasm_component_type_view_test)

add_executable(turbowasm_component_async_payload_test component_async_payload_test.c)
target_link_libraries(turbowasm_component_async_payload_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
target_include_directories(turbowasm_component_async_payload_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_async_payload_test PROPERTIES
  C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF FOLDER "wasm/tests/component")
add_test(NAME turbowasm_component_async_payload_test COMMAND turbowasm_component_async_payload_test)

add_executable(turbowasm_component_async_import_test component_async_import_test.c)
target_link_libraries(turbowasm_component_async_import_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
target_include_directories(turbowasm_component_async_import_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_async_import_test PROPERTIES
  C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF FOLDER "wasm/tests/component")
add_test(NAME turbowasm_component_async_import_test COMMAND turbowasm_component_async_import_test)

add_executable(turbowasm_component_async_resource_import_test component_async_resource_import_test.c)
target_link_libraries(turbowasm_component_async_resource_import_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
target_include_directories(turbowasm_component_async_resource_import_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_async_resource_import_test PROPERTIES
  C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF FOLDER "wasm/tests/component")
add_test(NAME turbowasm_component_async_resource_import_test COMMAND turbowasm_component_async_resource_import_test)

add_executable(turbowasm_component_endpoint_builtin_test component_endpoint_builtin_test.c)
target_link_libraries(turbowasm_component_endpoint_builtin_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
target_include_directories(turbowasm_component_endpoint_builtin_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_endpoint_builtin_test PROPERTIES
  C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_endpoint_builtin_test COMMAND turbowasm_component_endpoint_builtin_test)

add_executable(turbowasm_component_waitable_test component_waitable_test.c)
target_link_libraries(turbowasm_component_waitable_test
  PRIVATE TurboWasm::Runtime Salts::TinyTest)
target_include_directories(turbowasm_component_waitable_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_waitable_test PROPERTIES
  C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_waitable_test COMMAND turbowasm_component_waitable_test)

add_executable(turbowasm_component_endpoint_test component_endpoint_test.c)
target_link_libraries(turbowasm_component_endpoint_test
  PRIVATE TurboWasm::Runtime Salts::TinyTest)
target_include_directories(turbowasm_component_endpoint_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_endpoint_test PROPERTIES
  C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_endpoint_test COMMAND turbowasm_component_endpoint_test)

add_executable(turbowasm_component_endpoint_codec_test component_endpoint_codec_test.c)
target_link_libraries(turbowasm_component_endpoint_codec_test
  PRIVATE TurboWasm::Runtime Salts::TinyTest)
target_include_directories(turbowasm_component_endpoint_codec_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_endpoint_codec_test PROPERTIES
  C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_endpoint_codec_test COMMAND turbowasm_component_endpoint_codec_test)

add_executable(turbowasm_component_buffer_test component_buffer_test.c)
target_link_libraries(turbowasm_component_buffer_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
target_include_directories(turbowasm_component_buffer_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_component_buffer_test PROPERTIES
  C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
add_test(NAME turbowasm_component_buffer_test COMMAND turbowasm_component_buffer_test)

if(TARGET turbowasm_wasi02_core)
  add_executable(turbowasm_wasi02_descriptor_test
    wasi02_descriptor_test.c)
  target_link_libraries(turbowasm_wasi02_descriptor_test
    PRIVATE turbowasm_wasi02_core)
  target_include_directories(turbowasm_wasi02_descriptor_test
    PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  set_target_properties(turbowasm_wasi02_descriptor_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_descriptor_test
           COMMAND turbowasm_wasi02_descriptor_test)

  add_executable(turbowasm_wasi02_socket_descriptor_test
    wasi02_socket_descriptor_test.c)
  target_link_libraries(turbowasm_wasi02_socket_descriptor_test
    PRIVATE turbowasm_wasi02_core)
  target_include_directories(turbowasm_wasi02_socket_descriptor_test
    PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  set_target_properties(turbowasm_wasi02_socket_descriptor_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_socket_descriptor_test
           COMMAND turbowasm_wasi02_socket_descriptor_test)

  add_executable(turbowasm_wasi02_socket_u16_test
    wasi02_socket_u16_test.c)
  target_link_libraries(turbowasm_wasi02_socket_u16_test
    PRIVATE
      turbowasm_wasi02_core
      TurboWasm::Runtime)
  target_include_directories(turbowasm_wasi02_socket_u16_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(turbowasm_wasi02_socket_u16_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_socket_u16_test
           COMMAND turbowasm_wasi02_socket_u16_test)

  add_executable(turbowasm_wasi02_provider_test
    wasi02_provider_test.c)
  target_link_libraries(turbowasm_wasi02_provider_test
    PRIVATE
      turbowasm_wasi02_core
      TurboWasm::Runtime)
  target_include_directories(turbowasm_wasi02_provider_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(turbowasm_wasi02_provider_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_provider_test
           COMMAND turbowasm_wasi02_provider_test)

  add_executable(turbowasm_wasi02_component_exec_test
    wasi02_component_exec_test.c)
  target_link_libraries(turbowasm_wasi02_component_exec_test
    PRIVATE
      turbowasm_wasi02_core
      TurboWasm::Runtime)
  target_include_directories(turbowasm_wasi02_component_exec_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(turbowasm_wasi02_component_exec_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_component_exec_test
           COMMAND turbowasm_wasi02_component_exec_test)
endif()

if(TARGET turbowasm_wasi02_sockets_core)
  add_executable(turbowasm_wasi02_socket_component_bridge_test
    wasi02_socket_component_bridge_test.c)
  target_link_libraries(turbowasm_wasi02_socket_component_bridge_test
    PRIVATE
      turbowasm_wasi02_sockets_core
      turbowasm_wasi02_streams_core
      turbowasm_wasi02_poll_core
      turbowasm_wasi02_core
      TurboWasm::Component
      TurboWasm::Runtime)
  target_include_directories(turbowasm_wasi02_socket_component_bridge_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(
    turbowasm_wasi02_socket_component_bridge_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_socket_component_bridge_test
           COMMAND turbowasm_wasi02_socket_component_bridge_test)

  add_executable(turbowasm_wasi02_tcp_state_test
    wasi02_tcp_state_test.c)
  target_link_libraries(turbowasm_wasi02_tcp_state_test
    PRIVATE
      turbowasm_wasi02_sockets_core
      turbowasm_wasi02_streams_core
      turbowasm_wasi02_poll_core
      TurboWasm::Runtime)
  target_include_directories(turbowasm_wasi02_tcp_state_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(turbowasm_wasi02_tcp_state_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_tcp_state_test
           COMMAND turbowasm_wasi02_tcp_state_test)
endif()

if(TARGET turbowasm_wasi02_io)
    add_executable(turbowasm_wasi02_io_test wasi02_io_test.c)
    target_include_directories(turbowasm_wasi02_io_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
    target_link_libraries(turbowasm_wasi02_io_test PRIVATE turbowasm_wasi02_io Salts::TinyTest)
    add_test(NAME turbowasm_wasi02_io_test COMMAND turbowasm_wasi02_io_test)
endif()
if(TARGET turbowasm_wasi02_cnet_core)
  if(TARGET TurboWasm::WASI02CNet)
  add_executable(turbowasm_wasi02_cnet_network_test wasi02_cnet_network_test.c)
  target_include_directories(turbowasm_wasi02_cnet_network_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_link_libraries(turbowasm_wasi02_cnet_network_test PRIVATE TurboWasm::WASI02CNet Salts::TinyTest)
  add_test(NAME turbowasm_wasi02_cnet_network_test COMMAND turbowasm_wasi02_cnet_network_test)
  add_executable(turbowasm_wasi02_cnet_tcp_test wasi02_cnet_tcp_test.c)
  target_include_directories(turbowasm_wasi02_cnet_tcp_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_link_libraries(turbowasm_wasi02_cnet_tcp_test PRIVATE TurboWasm::WASI02CNet Salts::TinyTest)
  add_test(NAME turbowasm_wasi02_cnet_tcp_test COMMAND turbowasm_wasi02_cnet_tcp_test)
  foreach(_progress IN ITEMS external listener)
    add_executable(turbowasm_wasi02_cnet_${_progress}_progress_test
      wasi02_cnet_${_progress}_progress_test.c)
    target_link_libraries(turbowasm_wasi02_cnet_${_progress}_progress_test
      PRIVATE TurboWasm::WASI02CNet Salts::TinyTest)
    add_test(NAME turbowasm_wasi02_cnet_${_progress}_progress_test
      COMMAND turbowasm_wasi02_cnet_${_progress}_progress_test)
    set_tests_properties(turbowasm_wasi02_cnet_${_progress}_progress_test PROPERTIES TIMEOUT 30)
  endforeach()
  endif()
  add_executable(turbowasm_wasi02_cnet_control_test
    wasi02_cnet_control_test.c)
  target_link_libraries(turbowasm_wasi02_cnet_control_test
    PRIVATE
      turbowasm_wasi02_cnet_core
      Salts::CNet)
  target_include_directories(turbowasm_wasi02_cnet_control_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(turbowasm_wasi02_cnet_control_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_cnet_control_test
           COMMAND turbowasm_wasi02_cnet_control_test)
  # Salts::CNet is a released shared SDK dependency. Keep its runtime payload
  # explicit for CTest instead of relying on a system-wide Salts install.
  if(WIN32)
    set(_turbowasm_cnet_runtime_path PATH)
  elseif(APPLE)
    set(_turbowasm_cnet_runtime_path DYLD_LIBRARY_PATH)
  else()
    set(_turbowasm_cnet_runtime_path LD_LIBRARY_PATH)
  endif()
  # Preserve the launch-time toolchain/sanitizer path. ENVIRONMENT is a CMake
  # list, so embedding a Windows PATH there splits it into separate entries.
  set(_turbowasm_cnet_tests turbowasm_wasi02_cnet_control_test)
  if(TARGET turbowasm_wasi02_cnet_tcp_test)
    list(APPEND _turbowasm_cnet_tests turbowasm_wasi02_cnet_tcp_test turbowasm_wasi02_cnet_network_test
      turbowasm_wasi02_cnet_external_progress_test turbowasm_wasi02_cnet_listener_progress_test)
  endif()
  set_tests_properties(${_turbowasm_cnet_tests} PROPERTIES
    ENVIRONMENT_MODIFICATION
      "${_turbowasm_cnet_runtime_path}=path_list_prepend:$<TARGET_FILE_DIR:Salts::Core>;${_turbowasm_cnet_runtime_path}=path_list_prepend:$<TARGET_FILE_DIR:Salts::CNet>")
  unset(_turbowasm_cnet_runtime_path)
  unset(_turbowasm_cnet_tests)
endif()

set(_turbowasm_wasi02_fixture_dir
  "${PROJECT_SOURCE_DIR}/wasm/tests/wasi02/fixtures/generated")
if(TARGET turbowasm_wasi02)
  add_executable(turbowasm_component_wasi_resources_test component_wasi_resources_test.c)
  target_link_libraries(turbowasm_component_wasi_resources_test PRIVATE TurboWasm::WASI02 Salts::TinyTest)
  set_target_properties(turbowasm_component_wasi_resources_test PROPERTIES
    C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
  add_test(NAME turbowasm_component_wasi_resources_test COMMAND turbowasm_component_wasi_resources_test)
  add_executable(turbowasm_wasi02_toolchain_fixture_test
    wasi02_toolchain_fixture_test.c)
  target_link_libraries(turbowasm_wasi02_toolchain_fixture_test
    PRIVATE TurboWasm::WASI02)
  target_include_directories(turbowasm_wasi02_toolchain_fixture_test
    PRIVATE "${_turbowasm_wasi02_fixture_dir}")
  set_target_properties(
    turbowasm_wasi02_toolchain_fixture_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_toolchain_fixture_test
           COMMAND turbowasm_wasi02_toolchain_fixture_test)
endif()

if(TARGET turbowasm_wasi02)
  add_executable(turbowasm_wasi02_public_test
    wasi02_public_test.c)
  target_link_libraries(turbowasm_wasi02_public_test
    PRIVATE TurboWasm::WASI02)
  set_target_properties(turbowasm_wasi02_public_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_public_test
           COMMAND turbowasm_wasi02_public_test)
endif()

if(TARGET turbowasm_wasi02)
  add_executable(turbowasm_wasi02_toolchain_resume_test
    wasi02_toolchain_resume_test.c)
  target_link_libraries(turbowasm_wasi02_toolchain_resume_test
    PRIVATE TurboWasm::WASI02)
  target_include_directories(turbowasm_wasi02_toolchain_resume_test
    PRIVATE "${_turbowasm_wasi02_fixture_dir}")
  set_target_properties(
    turbowasm_wasi02_toolchain_resume_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_toolchain_resume_test
           COMMAND turbowasm_wasi02_toolchain_resume_test)
endif()

if(TARGET turbowasm_wasi02_exec_core)
  add_executable(turbowasm_wasi02_exec_test
    wasi02_exec_test.c)
  target_link_libraries(turbowasm_wasi02_exec_test
    PRIVATE
      turbowasm_wasi02_exec_core
      turbowasm_wasi02_core
      turbowasm_wasi02_poll_core
      turbowasm_wasi02_streams_core
      turbowasm_wasi02_fs_core
      TurboWasm::Component)
  target_include_directories(turbowasm_wasi02_exec_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(turbowasm_wasi02_exec_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_exec_test
           COMMAND turbowasm_wasi02_exec_test)
endif()

if(TARGET turbowasm_wasi02_streams_core)
  add_executable(turbowasm_wasi02_stdio_stream_test
    wasi02_stdio_stream_test.c)
  target_link_libraries(turbowasm_wasi02_stdio_stream_test
    PRIVATE
      turbowasm_wasi02_streams_core
      turbowasm_wasi02_core
      turbowasm_wasi02_poll_core
      TurboWasm::Component)
  target_include_directories(turbowasm_wasi02_stdio_stream_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(turbowasm_wasi02_stdio_stream_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_stdio_stream_test
           COMMAND turbowasm_wasi02_stdio_stream_test)

  add_executable(turbowasm_wasi02_stream_component_bridge_test
    wasi02_stream_component_bridge_test.c)
  target_link_libraries(turbowasm_wasi02_stream_component_bridge_test
    PRIVATE
      turbowasm_wasi02_streams_core
      turbowasm_wasi02_poll_core
      turbowasm_wasi02_core
      TurboWasm::Component)
  target_include_directories(turbowasm_wasi02_stream_component_bridge_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(
    turbowasm_wasi02_stream_component_bridge_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_stream_component_bridge_test
           COMMAND turbowasm_wasi02_stream_component_bridge_test)

  add_executable(turbowasm_wasi02_streams_test
    wasi02_streams_test.c)
  add_executable(turbowasm_wasi02_stream_allocation_test wasi02_stream_allocation_test.c)
  target_include_directories(turbowasm_wasi02_stream_allocation_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_link_libraries(turbowasm_wasi02_stream_allocation_test PRIVATE turbowasm_wasi02_streams_core TurboWasm::Component Salts::TinyTest)
  add_test(NAME turbowasm_wasi02_stream_allocation_test COMMAND turbowasm_wasi02_stream_allocation_test)
  target_link_libraries(turbowasm_wasi02_streams_test
    PRIVATE
      turbowasm_wasi02_streams_core
      turbowasm_wasi02_poll_core
      TurboWasm::Component)
  target_include_directories(turbowasm_wasi02_streams_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(turbowasm_wasi02_streams_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_streams_test
           COMMAND turbowasm_wasi02_streams_test)

  add_executable(turbowasm_wasi02_stream_blocking_test
    wasi02_stream_blocking_test.c)
  target_link_libraries(turbowasm_wasi02_stream_blocking_test
    PRIVATE
      turbowasm_wasi02_streams_core
      turbowasm_wasi02_poll_core
      TurboWasm::Runtime
      TurboWasm::Component)
  target_include_directories(turbowasm_wasi02_stream_blocking_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(turbowasm_wasi02_stream_blocking_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_stream_blocking_test
           COMMAND turbowasm_wasi02_stream_blocking_test)

  add_executable(turbowasm_wasi02_stream_output_blocking_test
    wasi02_stream_output_blocking_test.c)
  target_link_libraries(turbowasm_wasi02_stream_output_blocking_test
    PRIVATE
      turbowasm_wasi02_streams_core
      turbowasm_wasi02_poll_core
      TurboWasm::Runtime
      TurboWasm::Component)
  target_include_directories(turbowasm_wasi02_stream_output_blocking_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(turbowasm_wasi02_stream_output_blocking_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_stream_output_blocking_test
           COMMAND turbowasm_wasi02_stream_output_blocking_test)

  add_executable(turbowasm_wasi02_stream_splice_test
    wasi02_stream_splice_test.c)
  target_link_libraries(turbowasm_wasi02_stream_splice_test
    PRIVATE
      turbowasm_wasi02_streams_core
      turbowasm_wasi02_poll_core
      TurboWasm::Runtime
      TurboWasm::Component)
  target_include_directories(turbowasm_wasi02_stream_splice_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(turbowasm_wasi02_stream_splice_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_stream_splice_test
           COMMAND turbowasm_wasi02_stream_splice_test)
endif()

if(TARGET turbowasm_wasi02_poll_core)
  add_executable(turbowasm_wasi02_poll_test
    wasi02_poll_test.c)
  target_link_libraries(turbowasm_wasi02_poll_test
    PRIVATE
      turbowasm_wasi02_poll_core
      TurboWasm::Component)
  target_include_directories(turbowasm_wasi02_poll_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(turbowasm_wasi02_poll_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_poll_test
           COMMAND turbowasm_wasi02_poll_test)

  add_executable(turbowasm_wasi02_poll_wait_test
    wasi02_poll_wait_test.c)
  target_link_libraries(turbowasm_wasi02_poll_wait_test
    PRIVATE
      turbowasm_wasi02_poll_core
      TurboWasm::Runtime
      TurboWasm::Component)
  target_include_directories(turbowasm_wasi02_poll_wait_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(turbowasm_wasi02_poll_wait_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_poll_wait_test
           COMMAND turbowasm_wasi02_poll_wait_test)
endif()

if(TARGET turbowasm_wasi02_poll_native_io_core)
  add_executable(turbowasm_wasi02_poll_native_io_test
    wasi02_poll_native_io_test.c)
  target_link_libraries(turbowasm_wasi02_poll_native_io_test
    PRIVATE
      turbowasm_wasi02_poll_native_io_core
      turbowasm_wasi02_poll_core
      TurboWasm::NativeIO
      TurboWasm::Runtime)
  target_include_directories(turbowasm_wasi02_poll_native_io_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(turbowasm_wasi02_poll_native_io_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_poll_native_io_test
           COMMAND turbowasm_wasi02_poll_native_io_test)
endif()

if(TARGET turbowasm_wasi02_poll_native_io_core AND
   TARGET turbowasm_wasi02_sockets_core AND
   TARGET turbowasm_wasi02_streams_core)
  add_executable(turbowasm_wasi02_socket_native_io_test
    wasi02_socket_native_io_test.c)
  target_link_libraries(turbowasm_wasi02_socket_native_io_test
    PRIVATE
      turbowasm_wasi02_sockets_core
      turbowasm_wasi02_streams_core
      turbowasm_wasi02_poll_native_io_core
      turbowasm_wasi02_poll_core
      TurboWasm::NativeIO
      TurboWasm::Component
      TurboWasm::Runtime)
  target_include_directories(turbowasm_wasi02_socket_native_io_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(turbowasm_wasi02_socket_native_io_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_socket_native_io_test
           COMMAND turbowasm_wasi02_socket_native_io_test)
endif()

if(TARGET turbowasm_wasi02_fs_core)
  add_executable(turbowasm_wasi02_filesystem_test
    wasi02_filesystem_test.c)
  target_link_libraries(turbowasm_wasi02_filesystem_test
    PRIVATE
      turbowasm_wasi02_fs_core
      TurboWasm::WASI
      TurboWasm::Component)
  target_include_directories(turbowasm_wasi02_filesystem_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(turbowasm_wasi02_filesystem_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_filesystem_test
           COMMAND turbowasm_wasi02_filesystem_test)

  add_executable(turbowasm_wasi02_filesystem_ops_test
    wasi02_filesystem_ops_test.c)
  target_link_libraries(turbowasm_wasi02_filesystem_ops_test
    PRIVATE
      turbowasm_wasi02_fs_core
      TurboWasm::WASI
      TurboWasm::Component)
  target_include_directories(turbowasm_wasi02_filesystem_ops_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(turbowasm_wasi02_filesystem_ops_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_filesystem_ops_test
           COMMAND turbowasm_wasi02_filesystem_ops_test)

  add_executable(turbowasm_wasi02_filesystem_component_exec_test
    wasi02_filesystem_component_exec_test.c)
  target_link_libraries(turbowasm_wasi02_filesystem_component_exec_test
    PRIVATE
      turbowasm_wasi02_fs_core
      TurboWasm::WASI
      TurboWasm::Component)
  target_include_directories(turbowasm_wasi02_filesystem_component_exec_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(turbowasm_wasi02_filesystem_component_exec_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_filesystem_component_exec_test
           COMMAND turbowasm_wasi02_filesystem_component_exec_test)

  add_executable(turbowasm_wasi02_filesystem_method_exec_test
    wasi02_filesystem_method_exec_test.c)
  target_link_libraries(turbowasm_wasi02_filesystem_method_exec_test
    PRIVATE
      turbowasm_wasi02_fs_core
      TurboWasm::WASI
      TurboWasm::Component)
  target_include_directories(turbowasm_wasi02_filesystem_method_exec_test
    PRIVATE
      "${PROJECT_SOURCE_DIR}/wasm/src"
      "${PROJECT_SOURCE_DIR}/wasm/include")
  set_target_properties(
    turbowasm_wasi02_filesystem_method_exec_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi02_filesystem_method_exec_test
           COMMAND turbowasm_wasi02_filesystem_method_exec_test)
endif()

add_executable(turbowasm_runtime_config_test runtime_config_test.c)
target_link_libraries(turbowasm_runtime_config_test PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_runtime_config_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_runtime_config_test COMMAND turbowasm_runtime_config_test)

add_executable(turbowasm_simd_test simd_test.c)
target_link_libraries(turbowasm_simd_test PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_simd_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_simd_test COMMAND turbowasm_simd_test)

add_executable(turbowasm_header_cpp_test header_cpp_test.cpp)
target_link_libraries(turbowasm_header_cpp_test PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_header_cpp_test PROPERTIES
  CXX_STANDARD 17
  CXX_STANDARD_REQUIRED ON
  CXX_EXTENSIONS OFF)
add_test(NAME turbowasm_header_cpp_test COMMAND turbowasm_header_cpp_test)

add_executable(turbowasm_store_test store_test.c)
target_link_libraries(turbowasm_store_test PRIVATE TurboWasm::Runtime Salts::Core)
target_include_directories(turbowasm_store_test PRIVATE ${PROJECT_SOURCE_DIR}/wasm/src)
set_target_properties(turbowasm_store_test PROPERTIES
  C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
add_test(NAME turbowasm_store_test COMMAND turbowasm_store_test)

add_executable(turbowasm_semantic_type_test
  semantic_type_test.c)
target_link_libraries(turbowasm_semantic_type_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_semantic_type_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_semantic_type_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_semantic_type_test
         COMMAND turbowasm_semantic_type_test)

add_executable(turbowasm_validation_test validation_test.c)
target_link_libraries(turbowasm_validation_test PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_validation_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_validation_test COMMAND turbowasm_validation_test)

add_executable(turbowasm_linkage_validation_test linkage_validation_test.c)
target_link_libraries(turbowasm_linkage_validation_test PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_linkage_validation_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_linkage_validation_test
         COMMAND turbowasm_linkage_validation_test)

add_executable(turbowasm_tag_validation_test tag_validation_test.c)
target_link_libraries(turbowasm_tag_validation_test PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_tag_validation_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_tag_validation_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_tag_validation_test
         COMMAND turbowasm_tag_validation_test)

add_executable(turbowasm_eh_runtime_test eh_runtime_test.c)
target_link_libraries(turbowasm_eh_runtime_test PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_eh_runtime_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_eh_runtime_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_eh_runtime_test
         COMMAND turbowasm_eh_runtime_test)

add_executable(turbowasm_eh_cross_frame_test eh_cross_frame_test.c)
target_link_libraries(turbowasm_eh_cross_frame_test PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_eh_cross_frame_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_eh_cross_frame_test
         COMMAND turbowasm_eh_cross_frame_test)

add_executable(turbowasm_eh_validation_test eh_validation_test.c)
target_link_libraries(turbowasm_eh_validation_test PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_eh_validation_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_eh_validation_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_eh_validation_test
         COMMAND turbowasm_eh_validation_test)

add_executable(turbowasm_linked_tag_test linked_tag_test.c)
target_link_libraries(turbowasm_linked_tag_test PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_linked_tag_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_linked_tag_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_linked_tag_test
         COMMAND turbowasm_linked_tag_test)

add_executable(turbowasm_data_validation_test data_validation_test.c)
target_link_libraries(turbowasm_data_validation_test PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_data_validation_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_data_validation_test
         COMMAND turbowasm_data_validation_test)

add_executable(turbowasm_element_validation_test element_validation_test.c)
target_link_libraries(turbowasm_element_validation_test PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_element_validation_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_element_validation_test
         COMMAND turbowasm_element_validation_test)

add_executable(turbowasm_instruction_validation_test instruction_validation_test.c)
target_link_libraries(turbowasm_instruction_validation_test PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_instruction_validation_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_instruction_validation_test
         COMMAND turbowasm_instruction_validation_test)

add_executable(turbowasm_structured_control_validation_test
  structured_control_validation_test.c)
target_link_libraries(turbowasm_structured_control_validation_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_structured_control_validation_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_structured_control_validation_test
         COMMAND turbowasm_structured_control_validation_test)

add_executable(turbowasm_memory_numeric_validation_test
  memory_numeric_validation_test.c)
target_link_libraries(turbowasm_memory_numeric_validation_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_memory_numeric_validation_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_memory_numeric_validation_test
         COMMAND turbowasm_memory_numeric_validation_test)

add_executable(turbowasm_memory64_validation_test
  memory64_validation_test.c)
target_link_libraries(turbowasm_memory64_validation_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_memory64_validation_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_memory64_validation_test
         COMMAND turbowasm_memory64_validation_test)

add_executable(turbowasm_memory64_runtime_test
  memory64_runtime_test.c)
target_link_libraries(turbowasm_memory64_runtime_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_memory64_runtime_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_memory64_runtime_test
         COMMAND turbowasm_memory64_runtime_test)

add_executable(turbowasm_memory64_host_link_test
  memory64_host_link_test.c)
target_link_libraries(turbowasm_memory64_host_link_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_memory64_host_link_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_memory64_host_link_test
         COMMAND turbowasm_memory64_host_link_test)

add_executable(turbowasm_multi_memory_scalar_test
  multi_memory_scalar_test.c)
target_link_libraries(turbowasm_multi_memory_scalar_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_multi_memory_scalar_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_multi_memory_scalar_test
         COMMAND turbowasm_multi_memory_scalar_test)

add_executable(turbowasm_custom_page_size_test
  custom_page_size_test.c)
target_link_libraries(turbowasm_custom_page_size_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_custom_page_size_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_custom_page_size_test
         COMMAND turbowasm_custom_page_size_test)

add_executable(turbowasm_bulk_validation_test
  bulk_validation_test.c)
target_link_libraries(turbowasm_bulk_validation_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_bulk_validation_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_bulk_validation_test
         COMMAND turbowasm_bulk_validation_test)

add_executable(turbowasm_code_metadata_test
  code_metadata_test.c)
target_link_libraries(turbowasm_code_metadata_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_code_metadata_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_code_metadata_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_code_metadata_test
         COMMAND turbowasm_code_metadata_test)


add_executable(turbowasm_control_signature_metadata_test
  control_signature_metadata_test.c)
target_link_libraries(turbowasm_control_signature_metadata_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_control_signature_metadata_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_control_signature_metadata_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_control_signature_metadata_test
         COMMAND turbowasm_control_signature_metadata_test)

add_executable(turbowasm_instance_test
  instance_test.c)
target_link_libraries(turbowasm_instance_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_instance_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_instance_test
         COMMAND turbowasm_instance_test)


add_executable(turbowasm_scalar_numeric_runtime_test
  scalar_numeric_runtime_test.c)
target_link_libraries(turbowasm_scalar_numeric_runtime_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_scalar_numeric_runtime_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_scalar_numeric_runtime_test
         COMMAND turbowasm_scalar_numeric_runtime_test)


add_executable(turbowasm_linker_test
  linker_test.c)
target_link_libraries(turbowasm_linker_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_linker_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_linker_test
         COMMAND turbowasm_linker_test)

add_executable(turbowasm_shared_memory_access_test
  shared_memory_access_test.c)
target_link_libraries(turbowasm_shared_memory_access_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_shared_memory_access_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_shared_memory_access_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_shared_memory_access_test
         COMMAND turbowasm_shared_memory_access_test)

add_executable(turbowasm_host_function_test
  host_function_test.c)
target_link_libraries(turbowasm_host_function_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_host_function_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_host_function_test
         COMMAND turbowasm_host_function_test)

add_executable(turbowasm_host_memory_test
  host_memory_test.c)
add_executable(turbowasm_host_interrupt_test host_interrupt_test.c)
target_link_libraries(turbowasm_host_interrupt_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
set_target_properties(turbowasm_host_interrupt_test PROPERTIES FOLDER "wasm/tests/runtime")
add_test(NAME turbowasm_host_interrupt_test COMMAND turbowasm_host_interrupt_test)
add_executable(turbowasm_host_memory_copy_test host_memory_copy_test.c)
target_link_libraries(turbowasm_host_memory_copy_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
set_target_properties(turbowasm_host_memory_copy_test PROPERTIES
  FOLDER "wasm/tests/runtime" C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
add_test(NAME turbowasm_host_memory_copy_test COMMAND turbowasm_host_memory_copy_test)
target_link_libraries(turbowasm_host_memory_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_host_memory_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_host_memory_test
         COMMAND turbowasm_host_memory_test)

if(TURBOWASM_ENABLE_WASI_ADAPTER)
  add_executable(turbowasm_wasi_preview1_test
    wasi_preview1_test.c)
  target_link_libraries(turbowasm_wasi_preview1_test
    PRIVATE TurboWasm::WASI)
  set_target_properties(turbowasm_wasi_preview1_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_preview1_test
           COMMAND turbowasm_wasi_preview1_test)
endif()

if(TARGET TurboWasm::WASI)
  add_executable(turbowasm_wasi_preview1_sockets_test wasi_preview1_sockets_test.c)
  foreach(shared IN ITEMS FALSE TRUE)
    foreach(mir IN ITEMS FALSE TRUE)
      if(mir AND NOT TURBOWASM_ENABLE_MIR_JIT)
        continue()
      endif()
      set(threaded_suffix "")
      if(shared)
        string(APPEND threaded_suffix "_shared")
      endif()
      if(mir)
        string(APPEND threaded_suffix "_mir")
      endif()
      set(threaded_test "turbowasm_wasi_preview1_threaded${threaded_suffix}_test")
      add_executable(${threaded_test} wasi_preview1_threaded_test.c)
      target_link_libraries(${threaded_test} PRIVATE TurboWasm::WASI Salts::TinyTest Salts::Core)
      if(shared)
        target_compile_definitions(${threaded_test} PRIVATE TW_P1_SHARED=1)
      endif()
      if(mir)
        target_compile_definitions(${threaded_test} PRIVATE TW_P1_MIR=1)
        target_link_libraries(${threaded_test} PRIVATE turbowasm_mir_backend)
      endif()
      add_test(NAME ${threaded_test} COMMAND ${threaded_test})
      set_tests_properties(${threaded_test} PROPERTIES TIMEOUT 30)
    endforeach()
  endforeach()
  target_link_libraries(turbowasm_wasi_preview1_sockets_test PRIVATE TurboWasm::WASI Salts::TinyTest)
  add_test(NAME turbowasm_wasi_preview1_sockets_test COMMAND turbowasm_wasi_preview1_sockets_test)
  add_executable(turbowasm_wasi_preview1_sockets_shared_test wasi_preview1_sockets_test.c)
  target_compile_definitions(turbowasm_wasi_preview1_sockets_shared_test PRIVATE TW_P1_SHARED=1)
  target_link_libraries(turbowasm_wasi_preview1_sockets_shared_test PRIVATE TurboWasm::WASI Salts::TinyTest)
  add_test(NAME turbowasm_wasi_preview1_sockets_shared_test COMMAND turbowasm_wasi_preview1_sockets_shared_test)
  if(TURBOWASM_ENABLE_MIR_JIT)
    add_executable(turbowasm_wasi_preview1_sockets_mir_test wasi_preview1_sockets_test.c)
    target_compile_definitions(turbowasm_wasi_preview1_sockets_mir_test PRIVATE TW_P1_MIR=1)
    target_link_libraries(turbowasm_wasi_preview1_sockets_mir_test PRIVATE TurboWasm::WASI turbowasm_mir_backend Salts::TinyTest)
    add_test(NAME turbowasm_wasi_preview1_sockets_mir_test COMMAND turbowasm_wasi_preview1_sockets_mir_test)
    add_executable(turbowasm_wasi_preview1_sockets_shared_mir_test wasi_preview1_sockets_test.c)
    target_compile_definitions(turbowasm_wasi_preview1_sockets_shared_mir_test PRIVATE TW_P1_MIR=1 TW_P1_SHARED=1)
    target_link_libraries(turbowasm_wasi_preview1_sockets_shared_mir_test PRIVATE TurboWasm::WASI turbowasm_mir_backend Salts::TinyTest)
    add_test(NAME turbowasm_wasi_preview1_sockets_shared_mir_test COMMAND turbowasm_wasi_preview1_sockets_shared_mir_test)
  endif()
  if(TARGET TurboWasm::WASICNet)
    add_executable(turbowasm_wasi_preview1_cnet_test wasi_preview1_cnet_test.c)
    target_link_libraries(turbowasm_wasi_preview1_cnet_test PRIVATE TurboWasm::WASICNet Salts::TinyTest)
    add_test(NAME turbowasm_wasi_preview1_cnet_test COMMAND turbowasm_wasi_preview1_cnet_test)
    set_tests_properties(turbowasm_wasi_preview1_cnet_test PROPERTIES TIMEOUT 30)
    if(TURBOWASM_ENABLE_MIR_JIT)
      add_executable(turbowasm_wasi_preview1_cnet_mir_test wasi_preview1_cnet_test.c)
      target_compile_definitions(turbowasm_wasi_preview1_cnet_mir_test PRIVATE TW_P1_MIR=1)
      target_link_libraries(turbowasm_wasi_preview1_cnet_mir_test PRIVATE TurboWasm::WASICNet turbowasm_mir_backend Salts::TinyTest)
      add_test(NAME turbowasm_wasi_preview1_cnet_mir_test COMMAND turbowasm_wasi_preview1_cnet_mir_test)
      set_tests_properties(turbowasm_wasi_preview1_cnet_mir_test PROPERTIES TIMEOUT 30)
    endif()
  endif()
endif()

if(TURBOWASM_ENABLE_WASI_ADAPTER)
  add_executable(turbowasm_wasi_clock_random_test
    wasi_clock_random_test.c)
  target_link_libraries(turbowasm_wasi_clock_random_test
    PRIVATE TurboWasm::WASI)
  set_target_properties(turbowasm_wasi_clock_random_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_clock_random_test
           COMMAND turbowasm_wasi_clock_random_test)
endif()

if(TURBOWASM_ENABLE_WASI_ADAPTER)
  add_executable(turbowasm_wasi_fd_io_test
    wasi_fd_io_test.c)
  target_link_libraries(turbowasm_wasi_fd_io_test
    PRIVATE TurboWasm::WASI)
  set_target_properties(turbowasm_wasi_fd_io_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_fd_io_test
           COMMAND turbowasm_wasi_fd_io_test)
endif()

if(TURBOWASM_ENABLE_WASI_ADAPTER)
  add_executable(turbowasm_wasi_fs_test
    wasi_fs_test.c)
  target_link_libraries(turbowasm_wasi_fs_test
    PRIVATE TurboWasm::WASI)
  set_target_properties(turbowasm_wasi_fs_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_fs_test
           COMMAND turbowasm_wasi_fs_test)

  add_executable(turbowasm_wasi_fs_memory_test wasi_fs_memory_test.c)
  target_link_libraries(turbowasm_wasi_fs_memory_test PRIVATE TurboWasm::WASI Salts::TinyTest)
  set_target_properties(turbowasm_wasi_fs_memory_test PROPERTIES FOLDER "wasm/tests/wasi")
  add_test(NAME turbowasm_wasi_fs_memory_test COMMAND turbowasm_wasi_fs_memory_test)
  set_tests_properties(turbowasm_wasi_fs_memory_test PROPERTIES TIMEOUT 30)

  add_executable(turbowasm_wasi_path_memory_test wasi_path_memory_test.c)
  target_link_libraries(turbowasm_wasi_path_memory_test PRIVATE TurboWasm::WASI Salts::TinyTest)
  set_target_properties(turbowasm_wasi_path_memory_test PROPERTIES FOLDER "wasm/tests/wasi")
  add_test(NAME turbowasm_wasi_path_memory_test COMMAND turbowasm_wasi_path_memory_test)
  set_tests_properties(turbowasm_wasi_path_memory_test PROPERTIES TIMEOUT 60)

  add_executable(turbowasm_wasi_fs_concurrency_test wasi_fs_concurrency_test.c)
  add_executable(turbowasm_wasi_dispatch_test wasi_dispatch_test.c)
  target_link_libraries(turbowasm_wasi_dispatch_test PRIVATE TurboWasm::WASI Salts::Core Salts::TinyTest Salts::Core)
  target_include_directories(turbowasm_wasi_dispatch_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  set_target_properties(turbowasm_wasi_dispatch_test PROPERTIES FOLDER "wasm/tests/wasi")
  add_test(NAME turbowasm_wasi_dispatch_test COMMAND turbowasm_wasi_dispatch_test)
  set_tests_properties(turbowasm_wasi_dispatch_test PROPERTIES TIMEOUT 30)
  target_link_libraries(turbowasm_wasi_fs_concurrency_test PRIVATE TurboWasm::WASI Salts::TinyTest Salts::Core)
  target_include_directories(turbowasm_wasi_fs_concurrency_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  set_target_properties(turbowasm_wasi_fs_concurrency_test PROPERTIES FOLDER "wasm/tests/wasi")
  add_test(NAME turbowasm_wasi_fs_concurrency_test COMMAND turbowasm_wasi_fs_concurrency_test)
  set_tests_properties(turbowasm_wasi_fs_concurrency_test PROPERTIES TIMEOUT 30)
endif()

add_executable(turbowasm_host_wait_test
  host_wait_test.c)
target_link_libraries(turbowasm_host_wait_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_host_wait_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_host_wait_test
         COMMAND turbowasm_host_wait_test)


add_executable(turbowasm_linked_table_test
  linked_table_test.c)
target_link_libraries(turbowasm_linked_table_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_linked_table_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_linked_table_test
         COMMAND turbowasm_linked_table_test)

add_executable(turbowasm_structured_instance_test
  structured_instance_test.c)
target_link_libraries(turbowasm_structured_instance_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_structured_instance_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_structured_instance_test
         COMMAND turbowasm_structured_instance_test)

add_executable(turbowasm_retained_instance_metadata_test
  retained_instance_metadata_test.c)
target_link_libraries(turbowasm_retained_instance_metadata_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_retained_instance_metadata_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_retained_instance_metadata_test
         COMMAND turbowasm_retained_instance_metadata_test)

add_executable(turbowasm_retained_segment_metadata_test
  retained_segment_metadata_test.c)
target_link_libraries(turbowasm_retained_segment_metadata_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_retained_segment_metadata_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_retained_segment_metadata_test
         COMMAND turbowasm_retained_segment_metadata_test)

add_executable(turbowasm_instance_state_test
  instance_state_test.c)
target_link_libraries(turbowasm_instance_state_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_instance_state_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_instance_state_test
         COMMAND turbowasm_instance_state_test)

add_executable(turbowasm_reference_table_test
  reference_table_test.c)
target_link_libraries(turbowasm_reference_table_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_reference_table_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_reference_table_test
         COMMAND turbowasm_reference_table_test)

add_executable(turbowasm_function_reference_test function_reference_test.c)
target_link_libraries(turbowasm_function_reference_test PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_function_reference_test PROPERTIES
  C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
add_test(NAME turbowasm_function_reference_test COMMAND turbowasm_function_reference_test)


add_executable(turbowasm_funcref_identity_test
  funcref_identity_test.c)
target_link_libraries(turbowasm_funcref_identity_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_funcref_identity_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_funcref_identity_test
         COMMAND turbowasm_funcref_identity_test)

add_executable(turbowasm_bulk_runtime_test
  bulk_runtime_test.c)
target_link_libraries(turbowasm_bulk_runtime_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_bulk_runtime_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_bulk_runtime_test
         COMMAND turbowasm_bulk_runtime_test)

add_executable(turbowasm_simd_descriptor_validation_test
  simd_descriptor_validation_test.c)
target_link_libraries(turbowasm_simd_descriptor_validation_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_simd_descriptor_validation_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_simd_descriptor_validation_test
         COMMAND turbowasm_simd_descriptor_validation_test)

add_executable(turbowasm_simd_memory_validation_test
  simd_memory_validation_test.c)
target_link_libraries(turbowasm_simd_memory_validation_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_simd_memory_validation_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_simd_memory_validation_test
         COMMAND turbowasm_simd_memory_validation_test)

add_executable(turbowasm_simd_instance_test
  simd_instance_test.c)
target_link_libraries(turbowasm_simd_instance_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_simd_instance_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_simd_instance_test
         COMMAND turbowasm_simd_instance_test)

add_executable(turbowasm_simd_exec_table_test
  simd_exec_table_test.c)
target_link_libraries(turbowasm_simd_exec_table_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_simd_exec_table_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_simd_exec_table_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_simd_exec_table_test
         COMMAND turbowasm_simd_exec_table_test)

add_executable(turbowasm_simd_memory_instance_test
  simd_memory_instance_test.c)
target_link_libraries(turbowasm_simd_memory_instance_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_simd_memory_instance_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_simd_memory_instance_test
         COMMAND turbowasm_simd_memory_instance_test)

add_executable(turbowasm_simd_lane_instance_test
  simd_lane_instance_test.c)
target_link_libraries(turbowasm_simd_lane_instance_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_simd_lane_instance_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_simd_lane_instance_test
         COMMAND turbowasm_simd_lane_instance_test)


add_executable(turbowasm_simd_advanced_instance_test
  simd_advanced_instance_test.c)
target_link_libraries(turbowasm_simd_advanced_instance_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_simd_advanced_instance_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_simd_advanced_instance_test
         COMMAND turbowasm_simd_advanced_instance_test)


add_executable(turbowasm_simd_widen_instance_test
  simd_widen_instance_test.c)
target_link_libraries(turbowasm_simd_widen_instance_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_simd_widen_instance_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_simd_widen_instance_test
         COMMAND turbowasm_simd_widen_instance_test)


add_executable(turbowasm_simd_conversion_instance_test
  simd_conversion_instance_test.c)
target_link_libraries(turbowasm_simd_conversion_instance_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_simd_conversion_instance_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_simd_conversion_instance_test
         COMMAND turbowasm_simd_conversion_instance_test)


add_executable(turbowasm_execution_control_test
  execution_control_test.c)
add_executable(turbowasm_instance_start_test instance_start_test.c)
target_link_libraries(turbowasm_instance_start_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
target_include_directories(turbowasm_instance_start_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
target_compile_features(turbowasm_instance_start_test PRIVATE c_std_11)
set_target_properties(turbowasm_instance_start_test PROPERTIES FOLDER "wasm/tests/runtime")
add_test(NAME turbowasm_instance_start_test COMMAND turbowasm_instance_start_test)
set_tests_properties(turbowasm_instance_start_test PROPERTIES TIMEOUT 15)
target_link_libraries(turbowasm_execution_control_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_execution_control_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_execution_control_test
         COMMAND turbowasm_execution_control_test)

add_executable(turbowasm_resumable_execution_test
  resumable_execution_test.c)
target_link_libraries(turbowasm_resumable_execution_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_resumable_execution_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_resumable_execution_test
         COMMAND turbowasm_resumable_execution_test)


add_executable(turbowasm_jit_backend_contract_test
  jit_backend_contract_test.c)
target_link_libraries(turbowasm_jit_backend_contract_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_jit_backend_contract_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_jit_backend_contract_test
         COMMAND turbowasm_jit_backend_contract_test)


add_executable(turbowasm_jit_direct_call_helper_test
  jit_direct_call_helper_test.c)
target_link_libraries(turbowasm_jit_direct_call_helper_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_jit_direct_call_helper_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_jit_direct_call_helper_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_jit_direct_call_helper_test
         COMMAND turbowasm_jit_direct_call_helper_test)


add_executable(turbowasm_jit_tiering_test
  jit_tiering_test.c)
target_link_libraries(turbowasm_jit_tiering_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_jit_tiering_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_jit_tiering_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_jit_tiering_test
         COMMAND turbowasm_jit_tiering_test)


add_executable(turbowasm_jit_artifact_cache_test
  jit_artifact_cache_test.c)
target_link_libraries(turbowasm_jit_artifact_cache_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_jit_artifact_cache_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_jit_artifact_cache_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_jit_artifact_cache_test
         COMMAND turbowasm_jit_artifact_cache_test)


if(TURBOWASM_ENABLE_MIR_JIT)
  add_executable(turbowasm_mir_backend_test
    mir_backend_test.c)
  target_link_libraries(turbowasm_mir_backend_test
    PRIVATE
      turbowasm_mir_backend
      TurboWasm::Runtime)
  set_target_properties(turbowasm_mir_backend_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_mir_backend_test
           COMMAND turbowasm_mir_backend_test)

  add_executable(turbowasm_mir_scalar_lowering_test
    mir_scalar_lowering_test.c)
  target_link_libraries(turbowasm_mir_scalar_lowering_test
    PRIVATE
      turbowasm_mir_backend
      TurboWasm::Runtime)
  set_target_properties(turbowasm_mir_scalar_lowering_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_mir_scalar_lowering_test
           COMMAND turbowasm_mir_scalar_lowering_test)

  add_executable(turbowasm_mir_integer_locals_test
    mir_integer_locals_test.c)
  target_link_libraries(turbowasm_mir_integer_locals_test
    PRIVATE
      turbowasm_mir_backend
      TurboWasm::Runtime)
  set_target_properties(turbowasm_mir_integer_locals_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_mir_integer_locals_test
           COMMAND turbowasm_mir_integer_locals_test)

  add_executable(turbowasm_mir_float_lowering_test
    mir_float_lowering_test.c)
  target_link_libraries(turbowasm_mir_float_lowering_test
    PRIVATE
      turbowasm_mir_backend
      TurboWasm::Runtime)
  set_target_properties(turbowasm_mir_float_lowering_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_mir_float_lowering_test
           COMMAND turbowasm_mir_float_lowering_test)

  add_executable(turbowasm_mir_direct_call_test
    mir_direct_call_test.c)
  target_link_libraries(turbowasm_mir_direct_call_test
    PRIVATE
      turbowasm_mir_backend
      TurboWasm::Runtime)
  set_target_properties(turbowasm_mir_direct_call_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_mir_direct_call_test
           COMMAND turbowasm_mir_direct_call_test)

  add_executable(turbowasm_mir_differential_safety_test
    mir_differential_safety_test.c)
  target_link_libraries(turbowasm_mir_differential_safety_test
    PRIVATE
      turbowasm_mir_backend
      TurboWasm::Runtime)
  target_include_directories(turbowasm_mir_differential_safety_test
    PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  set_target_properties(turbowasm_mir_differential_safety_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_mir_differential_safety_test
           COMMAND turbowasm_mir_differential_safety_test)

  add_executable(turbowasm_mir_native_safe_point_test
    mir_native_safe_point_test.c)
  target_link_libraries(turbowasm_mir_native_safe_point_test
    PRIVATE
      turbowasm_mir_backend
      TurboWasm::Runtime)
  target_include_directories(turbowasm_mir_native_safe_point_test
    PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  set_target_properties(turbowasm_mir_native_safe_point_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_mir_native_safe_point_test
           COMMAND turbowasm_mir_native_safe_point_test)

  add_executable(turbowasm_mir_structured_control_test
    mir_structured_control_test.c)
  target_link_libraries(turbowasm_mir_structured_control_test
    PRIVATE
      turbowasm_mir_backend
      TurboWasm::Runtime)
  target_include_directories(turbowasm_mir_structured_control_test
    PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  set_target_properties(turbowasm_mir_structured_control_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_mir_structured_control_test
           COMMAND turbowasm_mir_structured_control_test)

  add_executable(turbowasm_mir_tiering_test
    mir_tiering_test.c)
  target_link_libraries(turbowasm_mir_tiering_test
    PRIVATE
      turbowasm_mir_backend
      TurboWasm::Runtime)
  target_include_directories(turbowasm_mir_tiering_test
    PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  set_target_properties(turbowasm_mir_tiering_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_mir_tiering_test
           COMMAND turbowasm_mir_tiering_test)

  add_executable(turbowasm_mir_tail_call_test
    mir_tail_call_test.c)
  target_link_libraries(turbowasm_mir_tail_call_test
    PRIVATE
      turbowasm_mir_backend
      TurboWasm::Runtime)
  target_include_directories(turbowasm_mir_tail_call_test
    PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  set_target_properties(turbowasm_mir_tail_call_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_mir_tail_call_test
           COMMAND turbowasm_mir_tail_call_test)

  add_executable(turbowasm_mir_simd_helper_lowering_test
    mir_simd_helper_lowering_test.c)
  target_link_libraries(turbowasm_mir_simd_helper_lowering_test
    PRIVATE
      turbowasm_mir_backend
      TurboWasm::Runtime)
  target_include_directories(turbowasm_mir_simd_helper_lowering_test
    PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  set_target_properties(turbowasm_mir_simd_helper_lowering_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_mir_simd_helper_lowering_test
           COMMAND turbowasm_mir_simd_helper_lowering_test)

  add_executable(turbowasm_mir_simd_structured_test
    mir_simd_structured_test.c)
  target_link_libraries(turbowasm_mir_simd_structured_test
    PRIVATE
      turbowasm_mir_backend
      TurboWasm::Runtime)
  target_include_directories(turbowasm_mir_simd_structured_test
    PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  set_target_properties(turbowasm_mir_simd_structured_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_mir_simd_structured_test
           COMMAND turbowasm_mir_simd_structured_test)
endif()

add_executable(turbowasm_jit_simd_helper_test
  jit_simd_helper_test.c)
target_link_libraries(turbowasm_jit_simd_helper_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_jit_simd_helper_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_jit_simd_helper_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_jit_simd_helper_test
         COMMAND turbowasm_jit_simd_helper_test)


if(TURBOWASM_ENABLE_WASI_NATIVE_IO_ADAPTER)
  add_executable(turbowasm_wasi_native_io_test
    wasi_native_io_test.c)
  target_link_libraries(turbowasm_wasi_native_io_test
    PRIVATE
      TurboWasm::WASI
      Salts::NativeIO)
  set_target_properties(turbowasm_wasi_native_io_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_native_io_test
           COMMAND turbowasm_wasi_native_io_test)
endif()

if(TURBOWASM_ENABLE_NATIVE_IO_ADAPTER)
  add_executable(turbowasm_native_io_adapter_test
    native_io_adapter_test.c)
  target_link_libraries(turbowasm_native_io_adapter_test
    PRIVATE TurboWasm::NativeIO)
  set_target_properties(turbowasm_native_io_adapter_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_native_io_adapter_test
           COMMAND turbowasm_native_io_adapter_test)

  add_executable(turbowasm_native_io_deterministic_test
    native_io_deterministic_test.c)
  target_link_libraries(turbowasm_native_io_deterministic_test
    PRIVATE
      TurboWasm::Runtime
      Salts::NativeIO)
  set_target_properties(turbowasm_native_io_deterministic_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_native_io_deterministic_test
           COMMAND turbowasm_native_io_deterministic_test)
endif()

if(TURBOWASM_ENABLE_CFLOW_ADAPTER)
  add_executable(turbowasm_cflow_adapter_test
    cflow_adapter_test.c)
  target_link_libraries(turbowasm_cflow_adapter_test
    PRIVATE TurboWasm::CFlow)
  set_target_properties(turbowasm_cflow_adapter_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_cflow_adapter_test
           COMMAND turbowasm_cflow_adapter_test)
endif()

if(TURBOWASM_ENABLE_WASI_ADAPTER)
  add_executable(turbowasm_wasi_smoke_corpus_test
    wasi_smoke_corpus_test.c)
  target_link_libraries(turbowasm_wasi_smoke_corpus_test
    PRIVATE TurboWasm::WASI)
  set_target_properties(turbowasm_wasi_smoke_corpus_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_smoke_corpus_test
           COMMAND turbowasm_wasi_smoke_corpus_test)
endif()

if(TURBOWASM_ENABLE_WASI_ADAPTER)
  add_executable(turbowasm_wasi_cmeta_manifest_test
    wasi_cmeta_manifest_test.c)
  target_link_libraries(turbowasm_wasi_cmeta_manifest_test
    PRIVATE TurboWasm::WASI)
  set_target_properties(turbowasm_wasi_cmeta_manifest_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_cmeta_manifest_test
           COMMAND turbowasm_wasi_cmeta_manifest_test)
endif()

if(TURBOWASM_ENABLE_WASI_ADAPTER)
  add_executable(turbowasm_wasi_adapter_plan_test
    wasi_adapter_plan_test.c)
  target_include_directories(turbowasm_wasi_adapter_plan_test
    PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_link_libraries(turbowasm_wasi_adapter_plan_test
    PRIVATE TurboWasm::WASI)
  set_target_properties(turbowasm_wasi_adapter_plan_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_adapter_plan_test
           COMMAND turbowasm_wasi_adapter_plan_test)
endif()

if(TURBOWASM_ENABLE_WASI_ADAPTER)
  add_executable(turbowasm_wasi_fs_seek_stat_test
    wasi_fs_seek_stat_test.c)
  target_link_libraries(turbowasm_wasi_fs_seek_stat_test
    PRIVATE TurboWasm::WASI)
  set_target_properties(turbowasm_wasi_fs_seek_stat_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_fs_seek_stat_test
           COMMAND turbowasm_wasi_fs_seek_stat_test)
endif()

if(TURBOWASM_ENABLE_WASI_ADAPTER)
  add_executable(turbowasm_wasi_fs_path_open_test
    wasi_fs_path_open_test.c)
  target_link_libraries(turbowasm_wasi_fs_path_open_test
    PRIVATE TurboWasm::WASI)
  set_target_properties(turbowasm_wasi_fs_path_open_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_fs_path_open_test
           COMMAND turbowasm_wasi_fs_path_open_test)
endif()

if(TURBOWASM_ENABLE_WASI_ADAPTER)
  add_executable(turbowasm_wasi_fs_path_stat_test
    wasi_fs_path_stat_test.c)
  target_link_libraries(turbowasm_wasi_fs_path_stat_test
    PRIVATE TurboWasm::WASI)
  set_target_properties(turbowasm_wasi_fs_path_stat_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_fs_path_stat_test
           COMMAND turbowasm_wasi_fs_path_stat_test)
endif()

if(TURBOWASM_ENABLE_WASI_ADAPTER)
  add_executable(turbowasm_wasi_fs_path_mutation_test
    wasi_fs_path_mutation_test.c)
  target_link_libraries(turbowasm_wasi_fs_path_mutation_test
    PRIVATE TurboWasm::WASI)
  set_target_properties(turbowasm_wasi_fs_path_mutation_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_fs_path_mutation_test
           COMMAND turbowasm_wasi_fs_path_mutation_test)
endif()

if(TURBOWASM_ENABLE_WASI_ADAPTER)
  add_executable(turbowasm_wasi_fs_readdir_test
    wasi_fs_readdir_test.c)
  target_link_libraries(turbowasm_wasi_fs_readdir_test
    PRIVATE TurboWasm::WASI)
  set_target_properties(turbowasm_wasi_fs_readdir_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_fs_readdir_test
           COMMAND turbowasm_wasi_fs_readdir_test)
endif()

if(TURBOWASM_ENABLE_WASI_ADAPTER)
  add_executable(turbowasm_wasi_fs_contract_fake_test
    wasi_fs_contract.c
    wasi_fs_contract_fake_test.c)
  target_link_libraries(turbowasm_wasi_fs_contract_fake_test
    PRIVATE TurboWasm::WASI)
  set_target_properties(turbowasm_wasi_fs_contract_fake_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_fs_contract_fake_test
           COMMAND turbowasm_wasi_fs_contract_fake_test)
endif()

if(TURBOWASM_ENABLE_WASI_HOST_FS_ADAPTER)
  add_executable(turbowasm_wasi_fs_host_concurrency_test wasi_fs_host_concurrency_test.c)
  target_link_libraries(turbowasm_wasi_fs_host_concurrency_test PRIVATE TurboWasm::WASIHostFS Salts::TinyTest Salts::Core)
  set_target_properties(turbowasm_wasi_fs_host_concurrency_test PROPERTIES FOLDER "wasm/tests/wasi")
  add_test(NAME turbowasm_wasi_fs_host_concurrency_test COMMAND turbowasm_wasi_fs_host_concurrency_test)
  set_tests_properties(turbowasm_wasi_fs_host_concurrency_test PROPERTIES TIMEOUT 60)

  add_executable(turbowasm_wasi_fs_contract_host_test
    wasi_fs_contract.c
    wasi02_fs_contract.c
    wasi_fs_contract_host_test.c)
  target_include_directories(turbowasm_wasi_fs_contract_host_test
    PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_link_libraries(turbowasm_wasi_fs_contract_host_test
    PRIVATE
      TurboWasm::WASIHostFS
      turbowasm_wasi02_fs_core
      turbowasm_wasi02_streams_core
      TurboWasm::Component)
  set_target_properties(
    turbowasm_wasi_fs_contract_host_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_fs_contract_host_test
           COMMAND turbowasm_wasi_fs_contract_host_test)

  add_executable(turbowasm_wasi_fs_host_security_test
    wasi_fs_host_security_test.c)
  target_link_libraries(turbowasm_wasi_fs_host_security_test
    PRIVATE TurboWasm::WASIHostFS)
  set_target_properties(
    turbowasm_wasi_fs_host_security_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_fs_host_security_test
           COMMAND turbowasm_wasi_fs_host_security_test)
endif()

if(TURBOWASM_ENABLE_WASI_LITTLEFS_ADAPTER)
  add_executable(turbowasm_wasi_fs_contract_littlefs_test
    wasi_fs_contract.c
    wasi02_fs_contract.c
    wasi_fs_contract_littlefs_test.c)
  target_include_directories(turbowasm_wasi_fs_contract_littlefs_test
    PRIVATE
      "${TURBOWASM_LITTLEFS_SOURCE_DIR}"
      "${PROJECT_SOURCE_DIR}/wasm/src")
  target_link_libraries(turbowasm_wasi_fs_contract_littlefs_test
    PRIVATE
      TurboWasm::WASILittleFS
      turbowasm_wasi02_fs_core
      turbowasm_wasi02_streams_core
      TurboWasm::Component)
  set_target_properties(
    turbowasm_wasi_fs_contract_littlefs_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_fs_contract_littlefs_test
           COMMAND turbowasm_wasi_fs_contract_littlefs_test)
endif()

add_executable(turbowasm_shared_memory_path_test
  shared_memory_path_test.c)
target_link_libraries(turbowasm_shared_memory_path_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_shared_memory_path_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_shared_memory_path_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_shared_memory_path_test
         COMMAND turbowasm_shared_memory_path_test)

add_executable(turbowasm_shared_memory_instance_test
  shared_memory_instance_test.c)
target_link_libraries(turbowasm_shared_memory_instance_test
  PRIVATE TurboWasm::Runtime Salts::Core)
target_include_directories(turbowasm_shared_memory_instance_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_shared_memory_instance_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_shared_memory_instance_test
         COMMAND turbowasm_shared_memory_instance_test)

add_executable(turbowasm_atomic_descriptor_test
  atomic_descriptor_test.c)
target_link_libraries(turbowasm_atomic_descriptor_test
  PRIVATE TurboWasm::Runtime)
target_include_directories(turbowasm_atomic_descriptor_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_atomic_descriptor_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_atomic_descriptor_test
         COMMAND turbowasm_atomic_descriptor_test)

add_executable(turbowasm_atomic_validation_test
  atomic_validation_test.c)
target_link_libraries(turbowasm_atomic_validation_test
  PRIVATE TurboWasm::Runtime)
set_target_properties(turbowasm_atomic_validation_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_atomic_validation_test
         COMMAND turbowasm_atomic_validation_test)

add_executable(turbowasm_atomic_runtime_test
  atomic_runtime_test.c)
target_link_libraries(turbowasm_atomic_runtime_test
  PRIVATE TurboWasm::Runtime Salts::Core)
target_include_directories(turbowasm_atomic_runtime_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_atomic_runtime_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_atomic_runtime_test
         COMMAND turbowasm_atomic_runtime_test)

add_executable(turbowasm_wait_notify_test
  wait_notify_test.c)
target_link_libraries(turbowasm_wait_notify_test
  PRIVATE TurboWasm::Runtime Salts::Core)
target_include_directories(turbowasm_wait_notify_test
  PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
set_target_properties(turbowasm_wait_notify_test PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF)
add_test(NAME turbowasm_wait_notify_test
         COMMAND turbowasm_wait_notify_test)
set_tests_properties(turbowasm_wait_notify_test PROPERTIES
  TIMEOUT 20)


if(TURBOWASM_ENABLE_WASI_THREADS_ADAPTER)
  add_executable(turbowasm_wasi_threads_test
    wasi_threads_test.c)
  target_link_libraries(turbowasm_wasi_threads_test
    PRIVATE TurboWasm::WASIThreads Salts::Core)
  set_target_properties(turbowasm_wasi_threads_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_threads_test
           COMMAND turbowasm_wasi_threads_test)
  set_tests_properties(turbowasm_wasi_threads_test PROPERTIES
    TIMEOUT 20)
  add_executable(turbowasm_wasi_threads_group_test
    wasi_threads_group_test.c)
  target_link_libraries(turbowasm_wasi_threads_group_test
    PRIVATE TurboWasm::WASIThreads Salts::Core)
  set_target_properties(turbowasm_wasi_threads_group_test PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_threads_group_test
           COMMAND turbowasm_wasi_threads_group_test)
  set_tests_properties(turbowasm_wasi_threads_group_test PROPERTIES
    TIMEOUT 20)

  add_executable(turbowasm_wasi_threads_terminal_test wasi_threads_terminal_test.c)
  target_link_libraries(turbowasm_wasi_threads_terminal_test
    PRIVATE TurboWasm::WASIThreads Salts::Core Salts::TinyTest)
  add_test(NAME turbowasm_wasi_threads_terminal_test COMMAND turbowasm_wasi_threads_terminal_test)
  set_tests_properties(turbowasm_wasi_threads_terminal_test PROPERTIES TIMEOUT 20)

  add_executable(turbowasm_wasi_threads_header_cpp_test
    wasi_threads_header_cpp_test.cpp)
  target_link_libraries(turbowasm_wasi_threads_header_cpp_test
    PRIVATE TurboWasm::WASIThreads)
  set_target_properties(turbowasm_wasi_threads_header_cpp_test PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF)
  add_test(NAME turbowasm_wasi_threads_header_cpp_test
           COMMAND turbowasm_wasi_threads_header_cpp_test)

  if(TURBOWASM_ENABLE_WASI_ADAPTER)
    add_executable(turbowasm_wasi_threads_proc_exit_test
      wasi_threads_proc_exit_test.c)
    target_link_libraries(turbowasm_wasi_threads_proc_exit_test
      PRIVATE
        TurboWasm::WASIThreads
        TurboWasm::WASI
        Salts::Core)
    set_target_properties(turbowasm_wasi_threads_proc_exit_test PROPERTIES
      C_STANDARD 11
      C_STANDARD_REQUIRED ON
      C_EXTENSIONS OFF)
    add_test(NAME turbowasm_wasi_threads_proc_exit_test
             COMMAND turbowasm_wasi_threads_proc_exit_test)
    set_tests_properties(turbowasm_wasi_threads_proc_exit_test PROPERTIES
      TIMEOUT 20)
  endif()
endif()

add_executable(turbowasm_memory64_execution_test memory64_execution_test.c)
target_include_directories(turbowasm_memory64_execution_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
target_link_libraries(turbowasm_memory64_execution_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
add_test(NAME turbowasm_memory64_execution_test COMMAND turbowasm_memory64_execution_test)

add_executable(turbowasm_eh_native_test eh_native_test.c)
target_include_directories(turbowasm_eh_native_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
target_link_libraries(turbowasm_eh_native_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
add_test(NAME turbowasm_eh_native_test COMMAND turbowasm_eh_native_test)

add_executable(turbowasm_resumable_native_test resumable_native_test.c)
target_include_directories(turbowasm_resumable_native_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
target_link_libraries(turbowasm_resumable_native_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
add_test(NAME turbowasm_resumable_native_test COMMAND turbowasm_resumable_native_test)

if(TARGET TurboWasm::Component)
  add_executable(turbowasm_component_indirect_lower_test component_indirect_lower_test.c)
  target_include_directories(turbowasm_component_indirect_lower_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_link_libraries(turbowasm_component_indirect_lower_test PRIVATE TurboWasm::Component Salts::TinyTest)
  add_test(NAME turbowasm_component_indirect_lower_test COMMAND turbowasm_component_indirect_lower_test)
  add_executable(turbowasm_component_local_lower_test component_local_lower_test.c)
  target_include_directories(turbowasm_component_local_lower_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_link_libraries(turbowasm_component_local_lower_test PRIVATE TurboWasm::Component Salts::TinyTest)
  add_test(NAME turbowasm_component_local_lower_test COMMAND turbowasm_component_local_lower_test)
  add_executable(turbowasm_component_realloc_execution_test component_realloc_execution_test.c)
  target_include_directories(turbowasm_component_realloc_execution_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_link_libraries(turbowasm_component_realloc_execution_test PRIVATE TurboWasm::Component Salts::TinyTest)
  add_test(NAME turbowasm_component_realloc_execution_test COMMAND turbowasm_component_realloc_execution_test)
  add_executable(turbowasm_component_resource_reentry_test component_resource_reentry_test.c)
  target_include_directories(turbowasm_component_resource_reentry_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_link_libraries(turbowasm_component_resource_reentry_test PRIVATE TurboWasm::Component Salts::TinyTest)
  add_test(NAME turbowasm_component_resource_reentry_test COMMAND turbowasm_component_resource_reentry_test)
  add_executable(turbowasm_component_shutdown_host_wait_test component_shutdown_host_wait_test.c)
  target_include_directories(turbowasm_component_shutdown_host_wait_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_link_libraries(turbowasm_component_shutdown_host_wait_test PRIVATE TurboWasm::Component Salts::TinyTest)
  set_target_properties(turbowasm_component_shutdown_host_wait_test PROPERTIES FOLDER "wasm/tests/component"
    C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
  add_test(NAME turbowasm_component_shutdown_host_wait_test COMMAND turbowasm_component_shutdown_host_wait_test)
  add_executable(turbowasm_component_post_return_test component_post_return_test.c)
  target_include_directories(turbowasm_component_post_return_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_link_libraries(turbowasm_component_post_return_test PRIVATE TurboWasm::Component Salts::TinyTest)
  add_test(NAME turbowasm_component_post_return_test COMMAND turbowasm_component_post_return_test)
  add_executable(turbowasm_component_encoding_test component_encoding_test.c)
  target_include_directories(turbowasm_component_encoding_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_link_libraries(turbowasm_component_encoding_test PRIVATE TurboWasm::Component Salts::TinyTest)
  add_test(NAME turbowasm_component_encoding_test COMMAND turbowasm_component_encoding_test)
endif()

add_executable(turbowasm_gc_native_test gc_native_test.c)
target_include_directories(turbowasm_gc_native_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
target_link_libraries(turbowasm_gc_native_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
add_test(NAME turbowasm_gc_native_test COMMAND turbowasm_gc_native_test)

add_executable(turbowasm_reference_native_test reference_native_test.c)
target_include_directories(turbowasm_reference_native_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
target_link_libraries(turbowasm_reference_native_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
add_test(NAME turbowasm_reference_native_test COMMAND turbowasm_reference_native_test)

add_executable(turbowasm_indirect_native_test indirect_native_test.c)
target_include_directories(turbowasm_indirect_native_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
target_link_libraries(turbowasm_indirect_native_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
add_test(NAME turbowasm_indirect_native_test COMMAND turbowasm_indirect_native_test)

add_executable(turbowasm_vector_calls_test vector_calls_test.c)
target_include_directories(turbowasm_vector_calls_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
target_link_libraries(turbowasm_vector_calls_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
add_test(NAME turbowasm_vector_calls_test COMMAND turbowasm_vector_calls_test)

add_executable(turbowasm_numeric_native_test numeric_native_test.c)
target_include_directories(turbowasm_numeric_native_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
target_link_libraries(turbowasm_numeric_native_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
add_test(NAME turbowasm_numeric_native_test COMMAND turbowasm_numeric_native_test)

add_executable(turbowasm_simd_native_test simd_native_test.c)
target_include_directories(turbowasm_simd_native_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
target_link_libraries(turbowasm_simd_native_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
add_test(NAME turbowasm_simd_native_test COMMAND turbowasm_simd_native_test)

add_executable(turbowasm_table_storage_test table_storage_test.c)
target_include_directories(turbowasm_table_storage_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
target_link_libraries(turbowasm_table_storage_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
add_test(NAME turbowasm_table_storage_test COMMAND turbowasm_table_storage_test)

add_executable(turbowasm_scalar_tail_calls_test scalar_tail_calls_test.c)
target_include_directories(turbowasm_scalar_tail_calls_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
target_link_libraries(turbowasm_scalar_tail_calls_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
add_test(NAME turbowasm_scalar_tail_calls_test COMMAND turbowasm_scalar_tail_calls_test)

add_executable(turbowasm_scalar_results_test scalar_results_test.c)
target_include_directories(turbowasm_scalar_results_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
target_link_libraries(turbowasm_scalar_results_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
add_test(NAME turbowasm_scalar_results_test COMMAND turbowasm_scalar_results_test)

add_executable(turbowasm_atomic_lowering_test atomic_lowering_test.c)
target_include_directories(turbowasm_atomic_lowering_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
target_link_libraries(turbowasm_atomic_lowering_test PRIVATE TurboWasm::Runtime Salts::TinyTest)
add_test(NAME turbowasm_atomic_lowering_test COMMAND turbowasm_atomic_lowering_test)

if(TURBOWASM_ENABLE_MIR_JIT)
  add_executable(turbowasm_mir_reference_test reference_native_test.c)
  target_include_directories(turbowasm_mir_reference_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_reference_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_reference_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  add_test(NAME turbowasm_mir_reference_test COMMAND turbowasm_mir_reference_test)

  add_executable(turbowasm_mir_gc_test gc_native_test.c)
  target_include_directories(turbowasm_mir_gc_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_gc_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_gc_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  add_test(NAME turbowasm_mir_gc_test COMMAND turbowasm_mir_gc_test)

  add_executable(turbowasm_mir_eh_test eh_native_test.c)
  target_include_directories(turbowasm_mir_eh_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_eh_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_eh_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  add_test(NAME turbowasm_mir_eh_test COMMAND turbowasm_mir_eh_test)

  add_executable(turbowasm_mir_resumable_test resumable_native_test.c)
  target_include_directories(turbowasm_mir_resumable_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_resumable_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_resumable_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  add_test(NAME turbowasm_mir_resumable_test COMMAND turbowasm_mir_resumable_test)

  add_executable(turbowasm_mir_component_task_test component_task_test.c)
  target_include_directories(turbowasm_mir_component_task_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_component_task_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_component_task_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  add_test(NAME turbowasm_mir_component_task_test COMMAND turbowasm_mir_component_task_test)

  add_executable(turbowasm_mir_component_async_call_test component_async_call_test.c)
  target_include_directories(turbowasm_mir_component_async_call_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_component_async_call_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_component_async_call_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  add_test(NAME turbowasm_mir_component_async_call_test COMMAND turbowasm_mir_component_async_call_test)

  add_executable(turbowasm_mir_component_async_exec_test component_async_exec_test.c)
  target_include_directories(turbowasm_mir_component_async_exec_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_component_async_exec_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_component_async_exec_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  set_target_properties(turbowasm_mir_component_async_exec_test PROPERTIES FOLDER "wasm/tests/component")
  add_test(NAME turbowasm_mir_component_async_exec_test COMMAND turbowasm_mir_component_async_exec_test)

  add_executable(turbowasm_mir_component_async_lower_test component_async_lower_test.c)
  target_include_directories(turbowasm_mir_component_async_lower_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_component_async_lower_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_component_async_lower_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  set_target_properties(turbowasm_mir_component_async_lower_test PROPERTIES FOLDER "wasm/tests/component")
  add_test(NAME turbowasm_mir_component_async_lower_test COMMAND turbowasm_mir_component_async_lower_test)

  add_executable(turbowasm_mir_component_async_payload_test component_async_payload_test.c)
  target_include_directories(turbowasm_mir_component_async_payload_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_component_async_payload_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_component_async_payload_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  set_target_properties(turbowasm_mir_component_async_payload_test PROPERTIES FOLDER "wasm/tests/component")
  add_test(NAME turbowasm_mir_component_async_payload_test COMMAND turbowasm_mir_component_async_payload_test)

  add_executable(turbowasm_mir_component_async_resource_import_test component_async_resource_import_test.c)
  target_include_directories(turbowasm_mir_component_async_resource_import_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_component_async_resource_import_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_component_async_resource_import_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  set_target_properties(turbowasm_mir_component_async_resource_import_test PROPERTIES FOLDER "wasm/tests/component")
  add_test(NAME turbowasm_mir_component_async_resource_import_test COMMAND turbowasm_mir_component_async_resource_import_test)

  add_executable(turbowasm_mir_component_async_import_test component_async_import_test.c)
  target_include_directories(turbowasm_mir_component_async_import_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_component_async_import_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_component_async_import_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  set_target_properties(turbowasm_mir_component_async_import_test PROPERTIES FOLDER "wasm/tests/component")
  add_test(NAME turbowasm_mir_component_async_import_test COMMAND turbowasm_mir_component_async_import_test)

  add_executable(turbowasm_mir_component_endpoint_builtin_test component_endpoint_builtin_test.c)
  target_include_directories(turbowasm_mir_component_endpoint_builtin_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_component_endpoint_builtin_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_component_endpoint_builtin_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  add_test(NAME turbowasm_mir_component_endpoint_builtin_test COMMAND turbowasm_mir_component_endpoint_builtin_test)
  if(TARGET TurboWasm::Component)
    add_executable(turbowasm_mir_component_host_task_test component_host_task_test.c)
    target_include_directories(turbowasm_mir_component_host_task_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
    target_compile_definitions(turbowasm_mir_component_host_task_test PRIVATE TURBOWASM_TEST_MIR=1)
    target_link_libraries(turbowasm_mir_component_host_task_test PRIVATE turbowasm_mir_backend TurboWasm::Component Salts::TinyTest)
    set_target_properties(turbowasm_mir_component_host_task_test PROPERTIES FOLDER "wasm/tests/component")
    add_test(NAME turbowasm_mir_component_host_task_test COMMAND turbowasm_mir_component_host_task_test)
    add_executable(turbowasm_mir_component_async_options_test component_async_options_test.c)
    target_link_libraries(turbowasm_mir_component_async_options_test PRIVATE turbowasm_mir_backend TurboWasm::Component Salts::TinyTest)
    target_include_directories(turbowasm_mir_component_async_options_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
    target_compile_definitions(turbowasm_mir_component_async_options_test PRIVATE TURBOWASM_TEST_MIR=1)
    set_target_properties(turbowasm_mir_component_async_options_test PROPERTIES FOLDER "wasm/tests/component"
      C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    add_test(NAME turbowasm_mir_component_async_options_test COMMAND turbowasm_mir_component_async_options_test)
    add_executable(turbowasm_mir_component_host_arguments_test component_host_arguments_test.c)
    target_include_directories(turbowasm_mir_component_host_arguments_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
    target_compile_definitions(turbowasm_mir_component_host_arguments_test PRIVATE TURBOWASM_TEST_MIR=1)
    target_link_libraries(turbowasm_mir_component_host_arguments_test PRIVATE turbowasm_mir_backend TurboWasm::Component Salts::TinyTest)
    set_target_properties(turbowasm_mir_component_host_arguments_test PROPERTIES FOLDER "wasm/tests/component")
    add_test(NAME turbowasm_mir_component_host_arguments_test COMMAND turbowasm_mir_component_host_arguments_test)
    add_executable(turbowasm_mir_component_indirect_lower_test component_indirect_lower_test.c)
    target_include_directories(turbowasm_mir_component_indirect_lower_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
    target_compile_definitions(turbowasm_mir_component_indirect_lower_test PRIVATE TURBOWASM_TEST_MIR=1)
    target_link_libraries(turbowasm_mir_component_indirect_lower_test PRIVATE turbowasm_mir_backend TurboWasm::Component Salts::TinyTest)
    add_test(NAME turbowasm_mir_component_indirect_lower_test COMMAND turbowasm_mir_component_indirect_lower_test)
    add_executable(turbowasm_mir_component_local_lower_test component_local_lower_test.c)
    target_include_directories(turbowasm_mir_component_local_lower_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
    target_compile_definitions(turbowasm_mir_component_local_lower_test PRIVATE TURBOWASM_TEST_MIR=1)
    target_link_libraries(turbowasm_mir_component_local_lower_test PRIVATE turbowasm_mir_backend TurboWasm::Component Salts::TinyTest)
    add_test(NAME turbowasm_mir_component_local_lower_test COMMAND turbowasm_mir_component_local_lower_test)
    add_executable(turbowasm_mir_component_realloc_execution_test component_realloc_execution_test.c)
    target_include_directories(turbowasm_mir_component_realloc_execution_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
    target_compile_definitions(turbowasm_mir_component_realloc_execution_test PRIVATE TURBOWASM_TEST_MIR=1)
    target_link_libraries(turbowasm_mir_component_realloc_execution_test PRIVATE turbowasm_mir_backend TurboWasm::Component Salts::TinyTest)
    add_test(NAME turbowasm_mir_component_realloc_execution_test COMMAND turbowasm_mir_component_realloc_execution_test)
    add_executable(turbowasm_mir_component_resource_reentry_test component_resource_reentry_test.c)
    target_include_directories(turbowasm_mir_component_resource_reentry_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
    target_compile_definitions(turbowasm_mir_component_resource_reentry_test PRIVATE TURBOWASM_TEST_MIR=1)
    target_link_libraries(turbowasm_mir_component_resource_reentry_test PRIVATE turbowasm_mir_backend TurboWasm::Component Salts::TinyTest)
    add_test(NAME turbowasm_mir_component_resource_reentry_test COMMAND turbowasm_mir_component_resource_reentry_test)
    add_executable(turbowasm_mir_component_shutdown_host_wait_test component_shutdown_host_wait_test.c)
    target_include_directories(turbowasm_mir_component_shutdown_host_wait_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
    target_compile_definitions(turbowasm_mir_component_shutdown_host_wait_test PRIVATE TURBOWASM_TEST_MIR=1)
    target_link_libraries(turbowasm_mir_component_shutdown_host_wait_test PRIVATE turbowasm_mir_backend TurboWasm::Component Salts::TinyTest)
    set_target_properties(turbowasm_mir_component_shutdown_host_wait_test PROPERTIES FOLDER "wasm/tests/component"
      C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    add_test(NAME turbowasm_mir_component_shutdown_host_wait_test COMMAND turbowasm_mir_component_shutdown_host_wait_test)
    add_executable(turbowasm_mir_component_post_return_test component_post_return_test.c)
    target_include_directories(turbowasm_mir_component_post_return_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
    target_compile_definitions(turbowasm_mir_component_post_return_test PRIVATE TURBOWASM_TEST_MIR=1)
    target_link_libraries(turbowasm_mir_component_post_return_test PRIVATE turbowasm_mir_backend TurboWasm::Component Salts::TinyTest)
    add_test(NAME turbowasm_mir_component_post_return_test COMMAND turbowasm_mir_component_post_return_test)
  endif()

  add_executable(turbowasm_mir_vector_calls_test vector_calls_test.c)
  target_include_directories(turbowasm_mir_vector_calls_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_vector_calls_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_vector_calls_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  add_test(NAME turbowasm_mir_vector_calls_test COMMAND turbowasm_mir_vector_calls_test)

  add_executable(turbowasm_mir_numeric_test numeric_native_test.c)
  target_include_directories(turbowasm_mir_numeric_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_numeric_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_numeric_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  add_test(NAME turbowasm_mir_numeric_test COMMAND turbowasm_mir_numeric_test)

  add_executable(turbowasm_mir_simd_native_test simd_native_test.c)
  target_include_directories(turbowasm_mir_simd_native_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_simd_native_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_simd_native_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  add_test(NAME turbowasm_mir_simd_native_test COMMAND turbowasm_mir_simd_native_test)

  add_executable(turbowasm_mir_indirect_test indirect_native_test.c)
  target_include_directories(turbowasm_mir_indirect_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_indirect_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_indirect_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  add_test(NAME turbowasm_mir_indirect_test COMMAND turbowasm_mir_indirect_test)

  add_executable(turbowasm_mir_table_storage_test table_storage_test.c)
  target_include_directories(turbowasm_mir_table_storage_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_table_storage_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_table_storage_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  add_test(NAME turbowasm_mir_table_storage_test COMMAND turbowasm_mir_table_storage_test)

  add_executable(turbowasm_mir_scalar_tail_calls_test scalar_tail_calls_test.c)
  target_include_directories(turbowasm_mir_scalar_tail_calls_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_scalar_tail_calls_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_scalar_tail_calls_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  add_test(NAME turbowasm_mir_scalar_tail_calls_test COMMAND turbowasm_mir_scalar_tail_calls_test)

  add_executable(turbowasm_mir_scalar_results_test scalar_results_test.c)
  target_include_directories(turbowasm_mir_scalar_results_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_scalar_results_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_scalar_results_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  add_test(NAME turbowasm_mir_scalar_results_test COMMAND turbowasm_mir_scalar_results_test)

  add_executable(turbowasm_mir_memory64_test memory64_execution_test.c)
  target_include_directories(turbowasm_mir_memory64_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_memory64_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_memory64_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  add_test(NAME turbowasm_mir_memory64_test COMMAND turbowasm_mir_memory64_test)

  add_executable(turbowasm_mir_atomic_lowering_test atomic_lowering_test.c)
  target_include_directories(turbowasm_mir_atomic_lowering_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_mir_atomic_lowering_test PRIVATE TURBOWASM_TEST_MIR=1)
  target_link_libraries(turbowasm_mir_atomic_lowering_test PRIVATE turbowasm_mir_backend TurboWasm::Runtime Salts::TinyTest)
  add_test(NAME turbowasm_mir_atomic_lowering_test COMMAND turbowasm_mir_atomic_lowering_test)
endif()

# Database capability admission: real Core Wasm import and canonical wire tests.
add_executable(turbowasm_database_admission_test database_admission_test.c)
target_link_libraries(turbowasm_database_admission_test PRIVATE TurboWasm::Database)
target_compile_features(turbowasm_database_admission_test PRIVATE c_std_11)
add_test(NAME turbowasm_database_admission_test COMMAND turbowasm_database_admission_test)
if(TURBOWASM_ENABLE_MIR_JIT)
  add_executable(turbowasm_database_admission_mir_test database_admission_test.c)
  target_include_directories(turbowasm_database_admission_mir_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_database_admission_mir_test PRIVATE TW_DB_TEST_MIR=1)
  target_link_libraries(turbowasm_database_admission_mir_test PRIVATE TurboWasm::Database turbowasm_mir_backend)
  target_compile_features(turbowasm_database_admission_mir_test PRIVATE c_std_11)
  add_test(NAME turbowasm_database_admission_mir_test COMMAND turbowasm_database_admission_mir_test)
endif()

add_executable(turbowasm_database_lifecycle_test database_lifecycle_test.c)
target_include_directories(turbowasm_database_lifecycle_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
target_link_libraries(turbowasm_database_lifecycle_test PRIVATE TurboWasm::Database)
target_compile_features(turbowasm_database_lifecycle_test PRIVATE c_std_11)
add_test(NAME turbowasm_database_lifecycle_test COMMAND turbowasm_database_lifecycle_test)

add_executable(turbowasm_database_bridge_test database_bridge_test.c)
target_include_directories(turbowasm_database_bridge_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
target_link_libraries(turbowasm_database_bridge_test PRIVATE TurboWasm::Database)
if(TARGET TurboWasm::DatabaseComponent)
  target_link_libraries(turbowasm_database_bridge_test PRIVATE TurboWasm::DatabaseComponent)
  target_compile_definitions(turbowasm_database_bridge_test PRIVATE TW_DB_TEST_COMPONENT=1)
endif()
target_compile_features(turbowasm_database_bridge_test PRIVATE c_std_11)
add_test(NAME turbowasm_database_bridge_test COMMAND turbowasm_database_bridge_test)
if(TURBOWASM_ENABLE_MIR_JIT)
  add_executable(turbowasm_database_bridge_mir_test database_bridge_test.c)
  target_include_directories(turbowasm_database_bridge_mir_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_database_bridge_mir_test PRIVATE TW_DB_TEST_MIR=1)
  target_link_libraries(turbowasm_database_bridge_mir_test PRIVATE TurboWasm::Database turbowasm_mir_backend)
  if(TARGET TurboWasm::DatabaseComponent)
    target_link_libraries(turbowasm_database_bridge_mir_test PRIVATE TurboWasm::DatabaseComponent)
    target_compile_definitions(turbowasm_database_bridge_mir_test PRIVATE TW_DB_TEST_COMPONENT=1)
  endif()
  target_compile_features(turbowasm_database_bridge_mir_test PRIVATE c_std_11)
  add_test(NAME turbowasm_database_bridge_mir_test COMMAND turbowasm_database_bridge_mir_test)
endif()

add_executable(turbowasm_database_worker_test database_worker_test.c)
target_link_libraries(turbowasm_database_worker_test PRIVATE TurboWasm::DatabaseWorker Salts::Core)
target_compile_features(turbowasm_database_worker_test PRIVATE c_std_11)
add_test(NAME turbowasm_database_worker_test COMMAND turbowasm_database_worker_test)
set_tests_properties(turbowasm_database_worker_test PROPERTIES TIMEOUT 60)
if(TURBOWASM_ENABLE_MIR_JIT)
  add_executable(turbowasm_database_worker_mir_test database_worker_test.c)
  target_include_directories(turbowasm_database_worker_mir_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_database_worker_mir_test PRIVATE TW_DB_TEST_MIR=1)
  target_link_libraries(turbowasm_database_worker_mir_test PRIVATE TurboWasm::DatabaseWorker turbowasm_mir_backend Salts::Core)
  target_compile_features(turbowasm_database_worker_mir_test PRIVATE c_std_11)
  add_test(NAME turbowasm_database_worker_mir_test COMMAND turbowasm_database_worker_mir_test)
  set_tests_properties(turbowasm_database_worker_mir_test PROPERTIES TIMEOUT 60)
endif()

# Real native SQLite through the existing database capability and worker.
add_executable(turbowasm_database_sqlite_test database_sqlite_test.c)
target_link_libraries(turbowasm_database_sqlite_test PRIVATE TurboWasm::DatabaseNative Orm::C Salts::Core)
if(TARGET TurboWasm::DatabaseComponent)
  target_link_libraries(turbowasm_database_sqlite_test PRIVATE TurboWasm::DatabaseComponent)
  target_include_directories(turbowasm_database_sqlite_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_database_sqlite_test PRIVATE TW_DB_TEST_COMPONENT=1)
endif()
target_compile_features(turbowasm_database_sqlite_test PRIVATE c_std_11)
add_test(NAME turbowasm_database_sqlite_test COMMAND turbowasm_database_sqlite_test)
set_tests_properties(turbowasm_database_sqlite_test PROPERTIES TIMEOUT 90)
if(TURBOWASM_ENABLE_MIR_JIT)
  add_executable(turbowasm_database_sqlite_mir_test database_sqlite_test.c)
  target_include_directories(turbowasm_database_sqlite_mir_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
  target_compile_definitions(turbowasm_database_sqlite_mir_test PRIVATE TW_DB_TEST_MIR=1)
  target_link_libraries(turbowasm_database_sqlite_mir_test PRIVATE TurboWasm::DatabaseNative turbowasm_mir_backend Orm::C Salts::Core)
  if(TARGET TurboWasm::DatabaseComponent)
    target_link_libraries(turbowasm_database_sqlite_mir_test PRIVATE TurboWasm::DatabaseComponent)
    target_compile_definitions(turbowasm_database_sqlite_mir_test PRIVATE TW_DB_TEST_COMPONENT=1)
  endif()
  target_compile_features(turbowasm_database_sqlite_mir_test PRIVATE c_std_11)
  add_test(NAME turbowasm_database_sqlite_mir_test COMMAND turbowasm_database_sqlite_mir_test)
  set_tests_properties(turbowasm_database_sqlite_mir_test PROPERTIES TIMEOUT 90)
endif()

# Linux x64 CI supplies the generated Components to both runtime tests.
foreach(db_sqlite_test IN ITEMS turbowasm_database_sqlite_test turbowasm_database_sqlite_mir_test)
  if(TARGET ${db_sqlite_test} AND TARGET TurboWasm::DatabaseComponent)
    foreach(db_fixture IN ITEMS TW_DB_COMPONENT_TOOLCHAIN_PATH TW_DB_COMPONENT_C_PATH)
      if(DEFINED ENV{${db_fixture}})
        target_compile_definitions(${db_sqlite_test} PRIVATE "${db_fixture}=\"$ENV{${db_fixture}}\"")
      endif()
    endforeach()
    if(DEFINED ENV{TW_DB_COMPONENT_C_PATH})
      target_link_libraries(${db_sqlite_test} PRIVATE TurboWasm::WASI02)
    endif()
  endif()
endforeach()

# Compile the actual source SDK and ordinary C guest on Linux x64, then run
# them through the existing SQLite and mixed live interpreter/MIR CTests. The other
# profiles still qualify the existing pinned multi-result Core fixtures.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
  set(db_guest_include -I "${PROJECT_SOURCE_DIR}/guest/include" -I "${PROJECT_SOURCE_DIR}/wasm/include")
  set(db_guest_flags --target=wasm32-unknown-unknown -std=c11 -ffreestanding -fno-builtin -fno-lto -O2)
  set(db_guest_imports "${CMAKE_CURRENT_BINARY_DIR}/database_imports.wasm.o")
  set(db_guest_object "${CMAKE_CURRENT_BINARY_DIR}/database_c_guest.wasm.o")
  set(db_guest_codec "${CMAKE_CURRENT_BINARY_DIR}/database_codec.wasm.o")
  set(db_guest_requests "${CMAKE_CURRENT_BINARY_DIR}/database_requests.wasm.o")
  set(db_guest_module "${CMAKE_CURRENT_BINARY_DIR}/database_c_guest.wasm")
  add_custom_command(OUTPUT "${db_guest_imports}" "${db_guest_object}" "${db_guest_codec}" "${db_guest_requests}" "${db_guest_module}"
    COMMAND "${CMAKE_C_COMPILER}" ${db_guest_flags} ${db_guest_include}
      -mmultivalue -Xclang -target-abi -Xclang experimental-mv
      -c "${PROJECT_SOURCE_DIR}/guest/src/database_imports.c" -o "${db_guest_imports}"
    COMMAND "${CMAKE_C_COMPILER}" ${db_guest_flags} ${db_guest_include}
      -c "${PROJECT_SOURCE_DIR}/wasm/src/database_codec.c" -o "${db_guest_codec}"
    COMMAND "${CMAKE_C_COMPILER}" ${db_guest_flags} ${db_guest_include}
      -c "${PROJECT_SOURCE_DIR}/guest/src/database_requests.c" -o "${db_guest_requests}"
    COMMAND "${CMAKE_C_COMPILER}" ${db_guest_flags} ${db_guest_include}
      -c "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/database_c_guest.c" -o "${db_guest_object}"
    COMMAND "${CMAKE_C_COMPILER}" --target=wasm32-unknown-unknown -nostdlib -fuse-ld=lld
      -Wl,--no-entry,--export=qualify_database,--export=qualify_mixed_database,--export=tw_db_guest_submit,--export=tw_db_guest_await,--export=tw_db_guest_read
      -Wl,--initial-memory=131072,--max-memory=131072,-z,stack-size=32768
      "${db_guest_imports}" "${db_guest_codec}" "${db_guest_requests}" "${db_guest_object}" -o "${db_guest_module}"
    DEPENDS "${PROJECT_SOURCE_DIR}/guest/src/database_imports.c"
      "${PROJECT_SOURCE_DIR}/guest/include/turbodb/db.h"
      "${PROJECT_SOURCE_DIR}/wasm/include/database_types.h"
      "${PROJECT_SOURCE_DIR}/wasm/include/database_codec.h"
      "${PROJECT_SOURCE_DIR}/wasm/src/database_codec.c"
      "${PROJECT_SOURCE_DIR}/guest/src/database_requests.c"
      "${CMAKE_CURRENT_SOURCE_DIR}/fixtures/database_c_guest.c"
    VERBATIM COMMAND_EXPAND_LISTS)
  add_custom_target(turbowasm_database_c_guest_fixture DEPENDS "${db_guest_module}")
  add_dependencies(turbowasm_database_sqlite_test turbowasm_database_c_guest_fixture)
  target_compile_definitions(turbowasm_database_sqlite_test PRIVATE TW_DB_C_GUEST_PATH="${db_guest_module}")
  if(TURBOWASM_ENABLE_MIR_JIT)
    add_dependencies(turbowasm_database_sqlite_mir_test turbowasm_database_c_guest_fixture)
    target_compile_definitions(turbowasm_database_sqlite_mir_test PRIVATE TW_DB_C_GUEST_PATH="${db_guest_module}")
  endif()
endif()

# The MySQL fixture is a real TLS database integration test. Its service is
# provisioned explicitly by the Linux x64 native workflow, never probed/skipped.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
  add_executable(turbowasm_database_mysql_test database_mysql_test.c)
  target_link_libraries(turbowasm_database_mysql_test PRIVATE TurboWasm::DatabaseNative Orm::C Salts::Core)
  if(TARGET TurboWasm::DatabaseComponent)
    target_link_libraries(turbowasm_database_mysql_test PRIVATE TurboWasm::DatabaseComponent)
    target_include_directories(turbowasm_database_mysql_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
    target_compile_definitions(turbowasm_database_mysql_test PRIVATE TW_DB_TEST_COMPONENT=1)
  endif()
  target_compile_features(turbowasm_database_mysql_test PRIVATE c_std_11)
  add_test(NAME turbowasm_database_mysql_test COMMAND turbowasm_database_mysql_test)
  set_tests_properties(turbowasm_database_mysql_test PROPERTIES TIMEOUT 120 LABELS mysql-live RUN_SERIAL TRUE)
  if(TURBOWASM_ENABLE_MIR_JIT)
    add_executable(turbowasm_database_mysql_mir_test database_mysql_test.c)
    target_include_directories(turbowasm_database_mysql_mir_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
    target_compile_definitions(turbowasm_database_mysql_mir_test PRIVATE TW_DB_TEST_MIR=1)
    target_link_libraries(turbowasm_database_mysql_mir_test PRIVATE TurboWasm::DatabaseNative turbowasm_mir_backend Orm::C Salts::Core)
    if(TARGET TurboWasm::DatabaseComponent)
      target_link_libraries(turbowasm_database_mysql_mir_test PRIVATE TurboWasm::DatabaseComponent)
      target_include_directories(turbowasm_database_mysql_mir_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
      target_compile_definitions(turbowasm_database_mysql_mir_test PRIVATE TW_DB_TEST_COMPONENT=1)
    endif()
    target_compile_features(turbowasm_database_mysql_mir_test PRIVATE c_std_11)
    add_test(NAME turbowasm_database_mysql_mir_test COMMAND turbowasm_database_mysql_mir_test)
    set_tests_properties(turbowasm_database_mysql_mir_test PROPERTIES TIMEOUT 120 LABELS mysql-live RUN_SERIAL TRUE)
  endif()
endif()

# Real Redis service, same Linux x64 native job as MySQL.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
  add_executable(turbowasm_database_redis_test database_redis_test.c)
  add_dependencies(turbowasm_database_redis_test turbowasm_database_c_guest_fixture)
  target_compile_definitions(turbowasm_database_redis_test PRIVATE TW_DB_C_GUEST_PATH="${db_guest_module}")
  target_link_libraries(turbowasm_database_redis_test PRIVATE TurboWasm::DatabaseNative Orm::C Salts::Core)
  if(TARGET TurboWasm::DatabaseComponent)
    target_link_libraries(turbowasm_database_redis_test PRIVATE TurboWasm::DatabaseComponent)
    target_include_directories(turbowasm_database_redis_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
    target_compile_definitions(turbowasm_database_redis_test PRIVATE TW_DB_TEST_COMPONENT=1)
  endif()
  target_compile_features(turbowasm_database_redis_test PRIVATE c_std_11)
  add_test(NAME turbowasm_database_redis_test COMMAND turbowasm_database_redis_test)
  set_tests_properties(turbowasm_database_redis_test PROPERTIES TIMEOUT 90 LABELS redis-live RUN_SERIAL TRUE)
  if(TURBOWASM_ENABLE_MIR_JIT)
    add_executable(turbowasm_database_redis_mir_test database_redis_test.c)
    add_dependencies(turbowasm_database_redis_mir_test turbowasm_database_c_guest_fixture)
    target_compile_definitions(turbowasm_database_redis_mir_test PRIVATE TW_DB_C_GUEST_PATH="${db_guest_module}")
    target_include_directories(turbowasm_database_redis_mir_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
    target_compile_definitions(turbowasm_database_redis_mir_test PRIVATE TW_DB_TEST_MIR=1)
    target_link_libraries(turbowasm_database_redis_mir_test PRIVATE TurboWasm::DatabaseNative turbowasm_mir_backend Orm::C Salts::Core)
    if(TARGET TurboWasm::DatabaseComponent)
      target_link_libraries(turbowasm_database_redis_mir_test PRIVATE TurboWasm::DatabaseComponent)
      target_include_directories(turbowasm_database_redis_mir_test PRIVATE "${PROJECT_SOURCE_DIR}/wasm/src")
      target_compile_definitions(turbowasm_database_redis_mir_test PRIVATE TW_DB_TEST_COMPONENT=1)
    endif()
    target_compile_features(turbowasm_database_redis_mir_test PRIVATE c_std_11)
    add_test(NAME turbowasm_database_redis_mir_test COMMAND turbowasm_database_redis_mir_test)
    set_tests_properties(turbowasm_database_redis_mir_test PROPERTIES TIMEOUT 90 LABELS redis-live RUN_SERIAL TRUE)
  endif()
endif()
