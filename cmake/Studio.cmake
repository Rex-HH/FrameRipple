# 独立设置工具只需系统内置 .NET Framework。采集与显示进程不加载 CLR。
set(fx "$ENV{WINDIR}/Microsoft.NET/Framework64/v4.0.30319")
set(studio "${CMAKE_BINARY_DIR}/$<CONFIG>/FrameRipple.Studio.exe")
set(ui "${CMAKE_CURRENT_SOURCE_DIR}/src/studio")
add_custom_command(OUTPUT "${studio}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/$<CONFIG>"
    COMMAND "${fx}/csc.exe" /nologo /codepage:65001 /target:winexe /platform:x64 /optimize+
        "/out:${studio}" "/reference:${fx}/WPF/PresentationCore.dll"
        "/reference:${fx}/WPF/PresentationFramework.dll" "/reference:${fx}/WPF/WindowsBase.dll"
        "/reference:${fx}/System.Xaml.dll" "/reference:${fx}/System.Web.Extensions.dll"
        "/reference:${fx}/System.Windows.Forms.dll" "/reference:${fx}/System.Drawing.dll"
        "/resource:${CMAKE_CURRENT_SOURCE_DIR}/contracts/metrics.json,metrics.json"
        "/resource:${CMAKE_CURRENT_SOURCE_DIR}/examples/studio.json,studio.json"
        "/resource:${CMAKE_CURRENT_SOURCE_DIR}/examples/diagnostic.json,diagnostic.json"
        "/resource:${ui}/Studio.xaml,Studio.xaml"
        Model.cs Studio.cs Preview.cs SelfTest.cs
    WORKING_DIRECTORY "${ui}"
    DEPENDS src/studio/Studio.xaml src/studio/Studio.cs src/studio/Model.cs src/studio/Preview.cs
        src/studio/SelfTest.cs contracts/metrics.json examples/studio.json examples/diagnostic.json
    VERBATIM)
add_custom_target(FrameRippleStudio ALL DEPENDS "${studio}")
add_dependencies(FrameRipple FrameRippleStudio)
if(BUILD_TESTING)
    add_test(NAME studio_contract COMMAND "${studio}" --selftest "${CMAKE_BINARY_DIR}/studio-test")
    set_tests_properties(studio_contract PROPERTIES TIMEOUT 20)
endif()
