# MuLite V7.1 经典 PK 精简补丁

> 以下内容仅记录 V7.1 迁移阶段。当前版本的安装、地图和资源体积见 [MuLite 首页](../README.md)。手动执行时请保留仓库根目录下的 `tools/`。

适用于由 [Mu-Linux 2465ad0](https://github.com/EmanuelCatania/Mu-Linux/tree/2465ad001ed6a8b3cb4bcf98a1eb9ef3f81f9a06) 生成的 MuLite V7 或该提交的原始完整 Git 工作树。本目录提供源码差异、升级工具、资源清单和路径测试。请使用自己的原始资源和构建环境。

## 从 V7 升级

在 Linux 或 WSL 的 Linux 文件系统中使用 Python 3.11+、Git 和 C++17 编译器。关闭客户端、启动器、网站和服务端，备份工作树、配置和数据库。保留原始换行符，保留仓库目录结构。如果从零开始，先按[根目录说明](../README.md)获取上游文件。进入 Mu-Linux 仓库根目录执行。

```sh
python3 ../MuLite-V7.1/install.py
python3 ../MuLite-V7.1/install.py --apply
python3 ../MuLite-V7.1/verify.py
python3 ../MuLite-V7.1/check_shared.py
git status --short
git diff --stat
git diff --cached --no-renames --name-status
```

第一步仅预检。第二步修改源码、配置和资源，并暂存清单中删除的资源文件。第三步在自定义配置前运行，核对版本、文件、共享路径、双图、技能和物品数据。第四步编译并运行共享路径的离线检查。请一并检查暂存区、工作区和新增文件。工具不会自动提交、推送、建库或删表。

原始仓库升级会先执行以前的迁移步骤，包含本地模型转换。第一步只能预检起始阶段，后续每个阶段应用前再检查。只运行顶层入口，base 仅供迁移。已升级 V7 的工作树需要保留 client/tools/mulite-v7-player.json 校验记录。若随包 Config.ini 或资源被改动，请保存个性化内容，用匹配的工作树安装，验证后合并。V7.1 阶段失败时尝试回滚本阶段，之前完成的阶段保留。

## 删除及保留范围

- 在 V7 的 2,080 个客户端资源中移除 47 份重复文件，以及 Tamachan、GM 和管理员标志的 10 个资源。安装前逐一核对副本和目标内容。ContentLayers 将旧路径解析到共享的实体文件，仍允许资源包覆盖请求路径。原装备道具和 NPC 编号保持不变。
- 删除 Tamachan 创建、移动、显示、活动消息分支，清理旧活动日程与提示。保留两图天气相关处理。删除 GM 头顶标志同步和 GM 放烟花命令，保留管理权限和物品触发的烟花效果。
- 移除扩展聊天 Emoji 选择器、短码自动替换、彩色字形渲染及设置。保留系统字体、中英文、UTF-8 聊天、经典聊天触发动作。
- 删除宠物自动拾金、追踪金币、配置和网站编辑选项。保留宠物模型、属性、跟随与环绕动作、手动拾取。原有网络字段改为保留字节，报文长度不变。
- 移除网站新闻发布、新闻页、旧活动倒计时、等级和转生榜及其按职业筛选。网站默认显示决斗榜，也保留战盟榜。后台登录转到账号管理。旧数据库记录原样保留。启动器的独立公告配置不变。
- 保留 V7 的地图、角色、技能、战斗特效、装备道具、65 个 WAV、登录选角、商店、交易、合成、仓库、战盟和组队。本版没有增加抽装备功能。

## 体积与发布

V7.1 清单保留 2,023 个文件，按转换前基础模型计算共 40,549,912 字节，约 38.67 MiB。相较 V7 逻辑大小减少 1,337,630 字节。若原资源已有硬链接，实际磁盘减少量可能更小。最终大小取决于本地模型，以校验输出为准。以上统计不含可执行文件、启动器和运行库。

按下列命令导出新的客户端资源目录。必须使用新客户端读取共享文件，部署时同步更新客户端、启动器、服务端、网站和更新清单。使用干净的发布目录，避免旧文件残留。回退时恢复匹配的备份程序、资源及配置。

```sh
python3 ../MuLite-V7.1/stage.py ../MuLite-V7.1-client
```

## 测试与构建

在 Mu-Linux 工作树根目录执行。离线测试不会连接数据库。若要运行网站，请按配套锁文件安装依赖。

```sh
bash server/tests/test-lite-pvp.sh
bash server/tests/test-lite-maps.sh
python3 client/tests/CharacterCreationPointer.py --native
python3 client/tools/mulite_maps.py
python3 server/tools/check-npcs.py --candidates 10
```

按上游构建环境准备 CMake、Make、Ninja、vcpkg、`VCPKG_ROOT` 和 MariaDB Connector/C 开发文件。以下命令用于 Linux x64。

```sh
(
  cd server &&
  cmake --preset linux-x64-release &&
  cmake --build --preset linux-x64-release --target GameServer DataServer mu-data
)
(
  cd client &&
  cmake --preset linux-x64-release &&
  cmake --build --preset linux-x64-release --target mu97k mu_lite_maps_test &&
  ctest --test-dir build/linux-x64-release -R '^lite_maps$' --output-on-failure
)
```


启动器可单独构建。

```sh
cmake -S client/src/launcher -B build/launcher -DCMAKE_BUILD_TYPE=Release
cmake --build build/launcher --config Release --target launcher
```

## 验证边界

Linux 下检查了 GameServer 链接及四职业登录、满级技能、换装、复活、两图 PK、命令映射。独立编译了 28 个改动的客户端和启动器 C++ 编译单元，部分依赖使用替代头文件。文本核心、字体排版、47 个共享路径及覆盖优先级、网页自定义道具测试通过。网页首页和榜单分支使用模拟查询测试。补丁安装、冲突、回滚、重复执行、清单和发布目录测试使用临时 Git 工作树与模拟资源。尚未完成完整客户端图形链接、Windows 实机、真实资源画面音效和数据库联机测试。发布前请在实际环境复核。
