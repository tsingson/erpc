# eRPC Go 代码生成与 Python 互通计划

更新时间：2026-07-24

## 一、当前上下文

### 1. 目标与范围

本轮目标是：

1. 在现有 erpcgen C++ 代码生成器中新增 Go 代码生成能力。
2. 第一阶段实现 Go 与 Python 的二进制互通验证：同一份 IDL，分别生成 Python/Go 代码，序列化为 .bin 并交叉反序列化验证。

### 2. 已完成实现

#### 2.1 Go 语言目标接入（erpcgen）

已完成以下接入：

1. CLI 新增 -g go 语言选项与分发逻辑。
2. Generator 语言枚举新增 Go。
3. 注解语言新增 go，支持 @go(...) 语义路径。
4. CMake/Makefile 已接入 GoGenerator 及 go 模板。

涉及文件：

1. erpcgen/src/erpcgen.cpp
2. erpcgen/src/Generator.hpp
3. erpcgen/src/Generator.cpp
4. erpcgen/src/types/Annotation.hpp
5. erpcgen/src/SymbolScanner.cpp
6. erpcgen/CMakeLists.txt
7. erpcgen/Makefile

#### 2.2 Go 生成器（第一版可执行实现）

已新增 Go 生成器：

1. erpcgen/src/GoGenerator.hpp
2. erpcgen/src/GoGenerator.cpp

当前能力：

1. 生成 const/enum/struct。
2. 为 struct 生成递归 Encode/Decode 逻辑（按字段展开）。
3. 覆盖类型：builtin、enum、nested struct、list、fixed array。

#### 2.3 Go 编解码模板（对齐 Python BasicCodec）

已新增模板：

1. erpcgen/src/templates/go_common.template
2. erpcgen/src/templates/go_coders.template

当前编解码规则（已对齐 Python BasicCodec）：

1. 小端序。
2. string 按 binary 规则编码：uint32 长度 + 字节。
3. binary：uint32 长度 + 字节。
4. list：uint32 长度 + 元素序列。
5. enum 以 int32 编解码。

#### 2.4 Python/Go 互通验证资产（Phase 1）

已新增：

1. test/go_python_interop/interop.erpc
2. test/go_python_interop/verify_interop.py
3. test/go_python_interop/README.md

验证脚本设计：

1. 同 IDL 生成 Python 与 Go 代码。
2. Python 序列化 -> py.bin，Go 反序列化并校验值。
3. Go 序列化 -> go.bin，Python 反序列化并校验值。
4. 对比 py.bin 与 go.bin 字节级一致。

## 二、当前阻塞

### 1. 本机构建链问题

当前机器无法编译新版 erpcgen，阻塞原因：

1. 系统 bison 为 /usr/bin/bison 2.3，版本过低。
2. erpcgen 语法文件需要 bison 3.x 才能正常生成 parser。

因此目前无法在本机完成“编译新版 erpcgen -> 执行互通脚本”的端到端闭环。

### 2. 非阻塞检查结论

以下检查已通过：

1. verify_interop.py 语法检查通过。
2. go_common/go_coders 模板可被 txt_to_c.py 正常转换。
3. 改动文件静态错误检查通过。

## 三、下一步工作

 

### P0：先解构建阻塞并产出可执行 erpcgen

1. 安装并使用 bison 3.x（建议 Homebrew）。
2. 修正本机 Homebrew 锁目录权限问题（当前存在 lock 创建失败）。
3. 确保 make/cmake 实际使用的 bison 是 3.x。
4. 成功构建含 Go 生成器改动的 erpcgen。

bison 3.x 已经安装在 /opt/homebrew/Cellar/bison/3.8.2/bin

验收标准：

1. erpcgen 可执行文件生成成功。
2. -g go 能正常运行并输出 go 代码。

### P1：执行第一阶段互通验证（必须完成）

运行：

1. python3 test/go_python_interop/verify_interop.py --erpcgen <path-to-new-erpcgen>

验收标准：

1. Python -> Go 反序列化校验通过。
2. Go -> Python 反序列化校验通过。
3. py.bin == go.bin。

### P2：补齐自动化入口

1. 将 verify_interop.py 集成到现有测试入口（可先作为独立 job/脚本目标）。
2. 在 README 或 test 文档中增加 Go/Python 互通说明。

验收标准：

1. CI 或本地一键可重复执行。
2. 失败时输出可定位日志（字段差异、十六进制摘要）。

### P3：进入第二阶段能力扩展

在 Phase 1 稳定后扩展：

1. union/non-encapsulated union 编解码。
2. nullable/byref 语义映射。
3. client/server stub 生成与调用路径互通验证。
4. 更复杂 IDL 覆盖（annotation、typedef 链、回调等）。

## 四、建议执行顺序（操作清单）

1. 解决 bison 版本与 Homebrew 权限问题。
2. 构建新版 erpcgen。
3. 运行 verify_interop.py 并固化结果。
4. 把互通验证纳入测试流程。
5. 开始 Phase 2 类型与语义扩展。
