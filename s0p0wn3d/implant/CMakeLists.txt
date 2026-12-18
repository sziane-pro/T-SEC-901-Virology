cmake_minimum_required(VERSION 3.15)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(sopown3d_implant LANGUAGES CXX RC)

# Le code utilise std::string::data() en lecture/ecriture : C++17 obligatoire.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(sopown3d_implant
    resources/app.rc
    src/main.cpp
    src/network.cpp
    src/beacon.cpp
    src/commands.cpp
    src/commands_file.cpp
    src/commands_system.cpp
    src/commands_shell.cpp
    src/error.cpp
    src/json.cpp
    src/persistence.cpp
    src/cleaner.cpp
    src/service.cpp
    src/log.cpp
    src/base64.cpp
    src/sha256.cpp
    src/c2_helpers.cpp
    src/commands_upload.cpp
    src/credential_access.cpp
    src/commands_cred.cpp  
)

# Les headers sont dans include/ (portee limitee a cette cible).
target_include_directories(sopown3d_implant PRIVATE include)

# WinHTTP pour le canal, IPHLPAPI pour ipconfig, WS2_32 pour les sockets.
target_link_libraries(sopown3d_implant PRIVATE
    winhttp
    ws2_32
    iphlpapi
    bcrypt
    dbghelp
    advapi32
    credui
)

# Pour supprimer l'affichage du terminal au double clic
set_target_properties(sopown3d_implant PROPERTIES
    WIN32_EXECUTABLE $<CONFIG:Release>)

target_link_options(sopown3d_implant PRIVATE
    $<$<CONFIG:Release>:/ENTRY:mainCRTStartup>)
