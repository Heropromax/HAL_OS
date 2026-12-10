# VSCode C++ 项目模板 (Windows)

## 项目说明
- 使用clangd来提供cpp服务和formatting
- 使用Ninja构建

## 系统要求
- 编译器MSVC 推荐安装Visual Studio
- 安装clangd，确保可执行二进制在系统path
- 安装Ninja，确保可执行二进制在系统path

## 程序编译Debug设置
- 选择 cmake使用的编译器和平台 Ctrl + Shift + P -> CMake: Select a Kit
- 选择 release 或 debug 模式：Ctrl + Shift + P -> CMake: Select a Variant
- 选择要测试/Debug的程序: Ctrl + Shift + P -> CMake: Set Launch/Debug Target

## 其他
- 有的时候编译不过可以删除build文件
- 修改`CMakeLists.txt`或新增代码文件时确保 `CTRL+S` 保存刷新CMake缓存
