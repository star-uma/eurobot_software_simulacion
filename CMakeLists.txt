cmake_minimum_required(VERSION 3.8)
project(eurobot_software_simulacion)

# Comprueba que el compilador sea compatible
if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Busca el motor de CMAKE
find_package(ament_cmake REQUIRED)

# Librerias de Gazebo Ignition 6 (targets modernos de CMake)
find_package(ignition-gazebo6 REQUIRED)
find_package(ignition-msgs8 REQUIRED)
find_package(ignition-transport11 REQUIRED)
find_package(ignition-plugin1 REQUIRED)

# Directorio de includes del paquete
include_directories(include)

# Compilar el plugin de succion como libreria compartida
add_library(suction_plugin SHARED src/suction_plugin.cpp)
target_link_libraries(suction_plugin
  ignition-gazebo6::ignition-gazebo6
  ignition-msgs8::ignition-msgs8
  ignition-transport11::ignition-transport11
  ignition-plugin1::ignition-plugin1
)

# Instalar la libreria del plugin en el directorio de libs del paquete
install(TARGETS suction_plugin
  DESTINATION lib/${PROJECT_NAME}
)

# Instalar cabecera
install(DIRECTORY include/
  DESTINATION include/${PROJECT_NAME}
)

# Instruccion para copiar las carpetas al compilar desde /src/ a install/share/
install(
  DIRECTORY  launch config worlds
  DESTINATION share/${PROJECT_NAME}
)

ament_package()
