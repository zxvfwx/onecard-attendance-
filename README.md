# 智慧考勤 · 食堂一卡通系统

一个用 **Qt 5.12 + C++11** 写的桌面考勤系统，集成了 **SeetaFace6 人脸识别**、
**STM32 + RC522 串口读卡器**、**SQLite 本地数据库**，同时具备食堂一卡通
（充值 / 消费 / 余额）功能。

> 适用于课程设计、嵌入式 + 上位机联合调试等场景。
> 没有摄像头或读卡器时，程序会自动降级为「模拟模式」，依然可以完整演示。

---

## 一、功能一览

### 考勤

| 功能 | 说明 |
|---|---|
| 人脸识别打卡 | SeetaFace6 检测 + 5 点关键点 + 1024 维特征，连续 3 帧确认防误判 |
| 刷卡打卡 | STM32 + RC522 读卡器，串口轮询 `get` 命令获取卡号 |
| 自动判断签到/签退 | 当天首次打卡为签到，第二次为签退 |
| 迟到 / 早退判定 | 按「上班时间 + 宽限分钟」自动计算，可配置 |
| 防重复打卡 | 同一天签退后再刷会提示「无需重复打卡」 |
| 人工补卡 | 摄像头/读卡器故障时，管理员可手动补录 |
| 考勤月历 | 「我的」页面用颜色标出正常 / 迟到 / 未签到，悬停看具体时间 |

### 一卡通（饭卡）

| 功能 | 说明 |
|---|---|
| 充值 | 快捷金额 + 自定义，写交易流水 |
| 消费 | 刷卡自动按当前时段扣对应餐次（早/午/晚/加餐） |
| 重复消费拦截 | 同一餐次当天只扣一次 |
| 单次限额 | 防止误扣，可在设置里调整 |
| 低余额提醒 | 低于阈值时界面标红提示 |
| 冲正 | 管理员撤销误扣 |
| 交易流水 | 完整记录金额、交易后余额，可导出 CSV |

### 账号与权限

| 角色 | 能做的事 |
|---|---|
| **管理员** | 打卡台、我的、员工管理、一卡通充值、考勤记录、报表、串口调试、系统设置 |
| **普通用户** | 打卡台、我的、考勤记录、报表 |

* 支持 **注册账号**（可选普通用户 / 管理员）
* 支持 **找回密码**（账户 + 注册手机号双重验证）
* 管理员注册需要 **注册码**（默认 `admin888`，防止随便注册管理员）

### 其它

* 报表统计：近 7 天营业额折线图、今日各部门签到柱状图（纯 QPainter 手绘）
* 串口调试页：十六进制收发、协议解析、一键把卡号绑定到员工
* CSV 导出：考勤明细、日汇总、交易流水（带 BOM，Excel 打开不乱码）
* 深色 / 浅色两套主题

---

## 二、目录结构

```
C++_item/
├─ AttendanceCardSystem.pro      Qt 工程文件（Qt Creator 直接打开）
├─ src/
│  ├─ main.cpp                   入口 + 命令行参数 + 业务自检
│  ├─ core/                      数据层
│  │  ├─ models.h                全部数据结构与配置项
│  │  ├─ database.{h,cpp}        SQLite 访问层（建表/CRUD/统计）
│  │  ├─ utils.{h,cpp}           时间/金额/哈希/特征序列化
│  │  └─ appcontext.{h,cpp}      全局上下文（当前用户、人脸引擎）
│  ├─ service/                   业务规则层
│  │  ├─ attendance_service.*    考勤判定（迟到/早退/防重复）
│  │  ├─ card_service.*          一卡通消费/充值/冲正
│  │  └─ report_service.*        CSV 导出
│  ├─ face/                      人脸相关
│  │  ├─ faceengine.*            SeetaFace6 封装（PIMPL）
│  │  └─ cameraworker.*          识别工作线程（自带帧时钟）
│  ├─ device/
│  │  └─ cardreader.*            串口读卡器（多协议自适应）
│  └─ ui/                        界面层
│     ├─ theme.*                 配色与 QSS
│     ├─ icons.*                 纯代码绘制的矢量图标
│     ├─ logindialog.*           登录
│     ├─ dialog_register.*       注册账号
│     ├─ dialog_resetpwd.*       找回密码
│     ├─ mainwindow.*            主窗口（顶部导航）
│     ├─ page_kiosk.*            打卡台
│     ├─ page_profile.*          我的（考勤日历 + 饭卡）
│     ├─ calendarwidget.*        手绘月历控件
│     ├─ page_employees.*        员工与发卡
│     ├─ page_cards.*            一卡通充值
│     ├─ page_records.*          考勤记录
│     ├─ page_meals.*            报表统计
│     ├─ page_serial.*           串口调试
│     ├─ page_settings.*         系统设置
│     ├─ facewidget.*            摄像头预览 + 人脸框叠加
│     ├─ dialog_employee.*       员工编辑
│     └─ dialog_enroll.*         人脸录入（3 张样本取平均）
├─ SeetaFace6/
│  ├─ include/                   SeetaFace6 头文件（117 个）
│  ├─ lib/                       *.dll 运行时库 + *.a 导入库
│  └─ models/                    人脸模型 —— 体积过大，不在仓库内，见下方获取方式
├─ tools/
│  ├─ build.ps1                  一键构建（含 Qt 依赖部署 + 打包便携目录）
│  ├─ deploy.ps1                 给任意构建产物补齐 Qt 运行时
│  └─ gen_import_libs.ps1        从 DLL 生成 MinGW 导入库
├─ docs/
│  ├─ 读卡器协议.md               STM32 固件协议说明
│  ├─ 使用说明.md                 面向使用者的上手指南
│  └─ screenshots/                界面截图
├─ build/                        构建输出（不进仓库）
└─ dist/                         便携发布目录（不进仓库）
```

> 仓库只包含源码与依赖库（约 23 MB）。`build/`、`dist/`、`models/` 不进版本控制。

---

## 三、环境要求

| 项目 | 版本 |
|---|---|
| Qt | 5.12.0 MinGW 64-bit（含 `sql`、`serialport`、`multimedia` 模块） |
| 编译器 | MinGW 7.3.0 64-bit（随 Qt 安装） |
| 操作系统 | Windows 10 / 11（Linux 也可，需自行准备 SeetaFace6 的 .so） |
| 人脸库 | SeetaFace6（头文件与 DLL 已放在 `SeetaFace6/`，**模型需另行下载**，见下） |

### 人脸模型获取

模型文件合计约 300 MB，体积超出仓库承载范围，因此**未纳入版本控制**。
首次使用前，把 SeetaFace6 官方模型放进 `SeetaFace6/models/`，至少需要这三个：

| 文件名 | 大小 | 用途 |
|---|---|---|
| `face_detector.csta` | 3.9 MB | 人脸检测 |
| `face_landmarker_pts5.csta` | 0.4 MB | 五点关键点 |
| `face_recognizer.csta` | 97.8 MB | 1024 维特征提取 |

来源：SeetaFace6 官方发布包（`SeetaFace6/models` 目录）。
放好之后运行 `tools\build.ps1`，脚本会自动把模型复制到输出目录。

> 缺少模型时程序仍可启动，但人脸功能会降级为模拟模式，界面会提示「人脸引擎未就绪」。

---

## 四、构建

### 方式一：Qt Creator（推荐给第一次打开的人）

1. 用 Qt Creator 打开 `AttendanceCardSystem.pro`
2. 选择套件 **Desktop Qt 5.12.0 MinGW 64-bit**
3. 直接点「构建 → 运行」

> 注意：如果 Qt Creator 报链接错误 `cannot find -lSeetaFaceDetector600`，
> 说明缺少导入库或路径有问题，请改用下面的方式二（会先修好依赖）。

### 方式二：命令行脚本（推荐，稳）

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1
```

常用参数：

```powershell
... build.ps1 -Clean      # 先清空 build 目录
... build.ps1 -Release    # release 构建
... build.ps1 -Run        # 构建完直接运行
```

产物：`build\debug\AttendanceCardSystem.exe`

**脚本帮你做了四件手工很容易踩坑的事：**

1. 如果 `SeetaFace6\lib` 下缺少 `.a` 导入库，自动调用 `gen_import_libs.ps1` 生成
2. 在 `build\` 下建立两个**纯英文名的目录联接**（`seeta_inc`、`deps`）指向含中文的
   真实目录 —— 因为 qmake 会把中文路径变成 `?`，mingw32-make 也会用 GBK
   传参给 g++，都会导致链接失败
3. 构建完把 Seeta 的 DLL 和 `models` 目录复制到 exe 旁边
4. 调用 `windeployqt` 部署 Qt 运行时（含 `platforms\qwindows.dll`、
   `sqldrivers\qsqlite.dll`），并做一次完整性校验 ——
   这一步不做的话，双击 exe 会报「找不到 Qt5Core.dll」

---

## 五、运行

### 最省事的方式：直接用便携发布版

双击：

```
dist\AttendanceCardSystem_release\AttendanceCardSystem.exe
```

这个目录是**自包含**的，已经打包好 Qt 运行时、SeetaFace6 的 DLL 和人脸模型，
可以整个文件夹拷到别的电脑（同样 Win10/11 64 位）直接运行，不需要装 Qt。

### 如果需要自己编译

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1 -Release
```

脚本会自动：编译 → 复制 Seeta DLL → 复制人脸模型 → 用 windeployqt 部署 Qt 运行时
→ 校验 → 生成 `dist\AttendanceCardSystem_release`。

### 在 Qt Creator 里构建之后

qmake 只负责编译，**不会把 Qt 的 DLL 拷到 exe 旁边**，
所以直接双击 `build\debug\xxx.exe` 会报「找不到 Qt5Cored.dll」。
在 Qt Creator 里能运行是因为 IDE 帮你设了 PATH。

解决办法 —— 构建完后跑一次部署脚本：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\deploy.ps1
```

它会自动找到 `build\release` 或 `build\debug` 下的 exe 并把依赖补齐，
之后双击就能运行。想顺便生成便携目录就加 `-Dist`。

### 默认账号

### 默认账号

| 角色 | 账户 | 密码 | 说明 |
|---|---|---|---|
| 管理员 | `A0001` | `admin123` | 张伟，可进后台 |
| 普通用户 | `STAFF01` | `staff123` | 演示用普通账号（仅打卡/查看） |

管理员注册码：`admin888`（可在数据库 `settings` 表 `admin_code` 项修改）

### 演示卡号

| 员工 | 工号 | 卡号 |
|---|---|---|
| 李娜 | A0002 | `5DBD072B`（已绑定真实卡） |
| 张伟 | A0001 | `0A1B2C01` |
| 王军 | A0003 | `0A1B2C03` |

### 调试用命令行参数

| 参数 | 作用 |
|---|---|
| `--demo-login` | 跳过登录，直接以管理员进入 |
| `--login-as=STAFF01` | 用指定工号进入（验证角色权限） |
| `--page=N` | 启动后直接切到第 N 页（0 打卡台 … 7 设置） |
| `--screenshot=路径` | 2.8 秒后截图并退出 |
| `--shot-dialog=login\|register\|reset` | 单独截图某个对话框 |
| `--self-test` | 运行业务自检后退出 |
| `--enroll-photo=<工号>=<图片>` | 用一张照片给该员工录入人脸（不需要摄像头） |
| `--recognize-photo=<图片>` | 用一张照片做识别测试，打印匹配到的员工和相似度 |
| `--db=路径` | 指定数据库文件 |

---

## 六、读卡器

配套硬件：**STM32F103 + RC522**，通过 **CH340**（USB 转串口）连电脑。

* 串口：自动识别 CH340 之类的 USB 串口（本机是 `COM5`）
* 波特率：**115200**（不是 9600！）
* 协议：程序主动发 `get`，读卡器回中文文本 `卡号:xx-xx-xx-xx`

详细协议见 [`docs/读卡器协议.md`](docs/读卡器协议.md)。

如果读卡器没接，程序会自动切成「模拟读卡器」，在打卡台按 **空格键** 即可模拟刷卡。
界面上也有「模拟刷卡」按钮。

---

## 七、没有人脸摄像头时怎么演示

有些电脑没有摄像头（或被系统策略挡住），这时人脸流程仍然可以完整演示。

### 照片模式

程序里内置了照片模式：把一张人脸照片当作识别输入，走完整的
「检测 → 提特征 → 比对 → 写考勤」链路。

> **仓库不含任何真实人脸图片。** 请自行准备一张正面单人照，命名为
> `sample/demo_face.jpg`（详见 `sample/README.md`）。`.gitignore` 已排除该目录下的
> 图片，你的照片不会被误提交。

```powershell
# 1. 用照片给员工录入人脸（不需要摄像头）
AttendanceCardSystem.exe --enroll-photo=A0011=D:\...\sample\demo_face.jpg

# 2. 验证这张照片能认出谁
AttendanceCardSystem.exe --recognize-photo=D:\...\sample\demo_face.jpg
#   输出：最相似: 张三（A0011）相似度 1.0000
#         阈值 0.62 -> 判定为同一人 ✅
```

在界面上也行：

1. 「员工」→ 选员工 → 录入人脸 → **上传照片** → 选图片 → 保存
2. 回到「打卡台」，点底部的 **「照片识别」** 按钮
3. 会走完整打卡流程：识别成功 → 判断签到/签退 → 写考勤 → 扣饭钱

程序启动时如果发现摄像头打不开，会自动切到照片模式（显示 `sample/demo_face.jpg`），
并在状态栏写明具体原因（比如 Windows 相机权限没开）。

### 摄像头明明有却打不开

Windows 11 里相机权限有**两个独立开关**，只开第一个的话只有商店应用能用，
桌面程序（exe）仍然被拒，报错是 `E_ACCESSDENIED`：

> 设置 → 隐私和安全性 → 摄像头
> ☑ 允许应用访问你的摄像头
> ☑ **让桌面应用访问摄像头** ← 这个必须也打开

---

## 八、常见问题

**Q：双击 exe 报「找不到 Qt5Cored.dll / Qt5Core.dll」**
qmake 不会自动拷贝 Qt 运行时。跑一次 `tools\deploy.ps1` 补齐依赖即可；
或者直接用 `dist\AttendanceCardSystem_release\AttendanceCardSystem.exe`。
（在 Qt Creator 里点“运行”不报错，是因为 IDE 帮忙设了 PATH。）

**Q：链接时报 `cannot find -lSeetaFaceDetector600`**
用 `tools\build.ps1` 构建。原因是工程路径含中文，qmake 把 `D:\嵌入式\...`
变成了 `D:\???\...`，`-L` 指向了不存在的目录。

**Q：程序启动就崩溃 / 收不到摄像头画面**
摄像头可能被其它程序（QQ、微信、相机应用）占用。程序会自动降级为模拟画面，
关掉占用摄像头的软件后重新进入打卡台即可。

**Q：`com5` 打开失败，提示 Access denied**
同一个串口只能一个程序独占。请先关闭「串口调试助手」再运行本程序（反之亦然）。

**Q：人脸识别认不出 / 误认**
在「系统设置 → 人脸识别」里调相似度阈值：偏高更容易认不出，偏低容易误认。
SeetaFace6 官方推荐 0.62。

**Q：人脸录入时提示「人脸太小」**
往摄像头靠近一点，让人脸框边长超过 90 像素。

**Q：想清空演示数据重来**
「系统设置 → 重置为演示数据」。注意会清空所有员工、考勤、消费记录。

**Q：数据库在哪**
`%APPDATA%\DemoCorp\AttendanceCardSystem\attendance.db`
（「系统设置 → 系统信息」里能看到完整路径）

---

## 九、已知限制

1. 只有 Windows 上验证过完整构建；Linux 需要自备 SeetaFace6 的 `.so` 和 `lib64`
2. 人脸库是本地比对，不支持多机同步
3. 读卡器依赖具体固件；换固件后需要在 `cardreader.cpp` 里补充对应解析规则
4. 饭卡余额存在本地数据库，**没有写回 M1 卡的钱包区**（固件支持
   `init/add/del/balance`，但本项目未使用卡片钱包，避免写坏卡）

---

## 十、界面截图

| 界面 | 截图 |
|---|---|
| 登录 | ![登录](docs/screenshots/01_登录.png) |
| 注册账号（可选普通用户 / 管理员） | ![注册](docs/screenshots/02_注册账号.png) |
| 重置密码（账户 + 手机号验证） | ![重置密码](docs/screenshots/03_重置密码.png) |
| 打卡台（人脸 + 刷卡） | ![打卡台](docs/screenshots/04_打卡台.png) |
| 我的（考勤日历 + 饭卡） | ![我的](docs/screenshots/05_我的_考勤日历.png) |
| 普通用户视角（后台菜单已隐藏） | ![普通用户](docs/screenshots/06_普通用户视角.png) |
| 员工与发卡 | ![员工](docs/screenshots/07_员工与发卡.png) |
| 一卡通充值 | ![一卡通](docs/screenshots/08_一卡通充值.png) |
| 串口调试 | ![串口](docs/screenshots/09_串口调试.png) |
| 系统设置 | ![设置](docs/screenshots/10_系统设置.png) |
| 报表统计 | ![报表](docs/screenshots/11_报表统计.png) |