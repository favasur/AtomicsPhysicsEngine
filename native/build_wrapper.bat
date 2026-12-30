@echo off
set VULKAN_SDK=C:\VulkanSDK\1.4.370.0
cd /d "C:\Users\User X\.config\freebuff-desktop\local-projects\dd81209f-dfde-4a00-8a5f-4de0af3490a4\native"
call "C:\Users\User X\.config\freebuff-desktop\local-projects\dd81209f-dfde-4a00-8a5f-4de0af3490a4\native\build.bat" > "C:\Users\User X\AppData\Local\Temp\engine-build.log" 2>&1
exit /b %errorlevel%
