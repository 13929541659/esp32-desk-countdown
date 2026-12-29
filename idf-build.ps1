# 显式 IDF 5.5.3 编译包装脚本（绕开 export.ps1 的 Python 探测问题）
# 用法: .\idf-build.ps1 set-target esp32s3 | .\idf-build.ps1 build | .\idf-build.ps1 flash -p COM4
$ErrorActionPreference = "Stop"

$env:IDF_PATH       = "C:\Espressif\frameworks\esp-idf-5.5.3\esp-idf-v5.5.3"
$env:IDF_TOOLS_PATH = "C:\Users\Admin\.espressif"
$env:IDF_PYTHON_ENV_PATH = "C:\Users\Admin\.espressif\python_env\idf5.5_py3.13_env"

$venv  = "C:\Users\Admin\.espressif\python_env\idf5.5_py3.13_env\Scripts"
$tool  = "C:\Users\Admin\.espressif\tools"
$paths = @(
    $venv,
    "$tool\cmake\3.30.2\bin",
    "$tool\ninja\1.12.1",
    "$tool\xtensa-esp-elf\esp-14.2.0_20251107\xtensa-esp-elf\bin",
    "$tool\riscv32-esp-elf\esp-14.2.0_20251107\riscv32-esp-elf\bin"
)
$env:PATH = ($paths -join ';') + ';' + $env:PATH

$py = "$venv\python.exe"
& $py "$env:IDF_PATH\tools\idf.py" @args
exit $LASTEXITCODE
