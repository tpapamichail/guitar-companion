# gc_ui: Components, LookAndFeel, commands and debug automation.
add_library(gc_ui STATIC)
gc_target_defaults(gc_ui)
target_include_directories(gc_ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(gc_ui PUBLIC gc_hosting)
target_compile_definitions(gc_ui PUBLIC GC_DEBUG_AUTOMATION=$<BOOL:${GC_DEBUG_AUTOMATION}>)
target_sources(gc_ui PRIVATE src/MainComponent.cpp src/MainWindow.cpp src/Theme.cpp src/GcLookAndFeel.cpp src/CommandRegistry.cpp)

# The application: Main.cpp only; everything else lives in gc_ui.
juce_add_gui_app(GuitarCompanion
    PRODUCT_NAME "Guitar Companion"
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "Guitar Companion"
    BUNDLE_ID "app.guitarcompanion.GuitarCompanion"
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Guitar Companion listens to your guitar input for the tuner, monitoring and recording takes. Audio stays on this computer.")
gc_target_defaults(GuitarCompanion)
target_sources(GuitarCompanion PRIVATE src/Main.cpp)
target_link_libraries(GuitarCompanion PRIVATE gc_ui)
target_compile_definitions(GuitarCompanion PRIVATE
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:GuitarCompanion,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:GuitarCompanion,JUCE_VERSION>")
