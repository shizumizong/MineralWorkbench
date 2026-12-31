# 跨语言调用协议（Qt C++ ↔ Python）

C++ 侧通过 `QProcess` 启动 Python 子进程，三者共用同一套约定：

- **按行收发 JSON**：一行一个 JSON 对象，UTF-8 编码；
- **协议消息以 `@@` 前缀**，其余 stdout 行（Ultralytics / ONNX Runtime 的日志）原样进入界面日志视图；
- **请求可带 `id`**，响应原样回传 `id`，Qt 端据此把响应配给对应请求；
- **错误以事件形式回传**：`@@{"t":"error","msg":"..."}`，不让子进程异常退出而界面无感知；
- 每个进程启动后先发一条 `ready`（推理服务）或 `start`（训练、量化）事件，Qt 端据此切换状态。

进程与脚本对应关系：

| 进程 | 启动时机 | 脚本 | 传输内容 |
|---|---|---|---|
| 常驻推理服务 | 登录后由 `ServiceHub` 拉起，随程序退出 | `scripts/qt_service.py` | 单张图片的 Top-K 分类结果 |
| 训练进程 | 点击“开始训练”时 | `scripts/qt_train.py` | 每个 epoch 的 loss / top1 / top5 / lr |
| 量化进程 | 点击“开始量化”时 | `scripts/qt_quantize.py` | 阶段、校准进度、最终指标 |

---

## 1. 推理服务 `qt_service.py`

启动参数：`--root <工程根>`、`--pt`、`--onnx`、`--int8`、`--imgsz 224`、`--device cpu`、`--threads 4`。
默认模型路径：`<root>/models/mineral_fp32.onnx`、`<root>/models/mineral_int8.onnx`，PyTorch 权重自动取 `runs/` 下最新 `best.pt`。

### 请求（stdin）

| cmd | 字段 | 说明 |
|---|---|---|
| `predict` | `backend`: `pt` / `onnx` / `int8`，`image`: 图片绝对路径，`top`: 返回类别数（默认 5） | 首次使用某后端时自动加载并缓存会话 |
| `load` | `backend`，`path`（可选） | 预加载或切换指定后端模型 |
| `info` | — | 查询类别表、输入尺寸、已加载的后端 |
| `quit` | — | 退出服务 |

### 响应 / 事件（stdout）

```
@@{"t":"ready","classes":["biotite","bornite","chrysocolla","malachite","muscovite","pyrite","quartz"],"imgsz":224,"onnx":true,"int8":true}
@@{"t":"loaded","backend":"int8","path":".../models/mineral_int8.onnx","ms":118.6}
@@{"t":"result","backend":"int8","file":"L001.jpg","ms":11.1,"top":[{"name":"chrysocolla","prob":0.992157},{"name":"malachite","prob":0.003922}]}
@@{"t":"info","classes":[...],"imgsz":224,"loaded":["onnx","int8"]}
@@{"t":"error","msg":"ValueError: ..."}
```

### 预处理（三后端共用，保证结果可比）

PIL 读图 → RGB → 等比 Resize 到 `224×224` 的短边 → 中心裁剪 224×224 → 转 float32 / 255 → 按 ImageNet 均值方差归一化 → CHW + batch 维 → `images` 输入。
PyTorch 与 ONNX Runtime 共用同一套预处理与 softmax 后处理；`pt` 后端直接调用 `ultralytics.YOLO`，`onnx/int8` 调用 `onnxruntime.InferenceSession`。

---

## 2. 训练进程 `qt_train.py`

启动参数：`--model yolo26-cls.yaml`、`--epochs`、`--batch 32`、`--imgsz 224`、`--device 0`、`--workers 4`、`--project <root>/runs`、`--name <输出名>`、`--data`（默认 `<root>/datasets/.yolo_cls`，由 `datasets/训练集`、`datasets/验证集` 目录联接而来）。

```
@@{"t":"start","model":"yolo26-cls.yaml","data":"...\\datasets\\.yolo_cls","epochs":100,"imgsz":224,"device":"0"}
@@{"t":"epoch","e":1,"loss":1.7953,"top1":0.37679,"top5":0.93393,"lr":0.000301,"sec":80.5}
@@{"t":"done","best":".../runs/mineral_yolo26n_cls-4/weights/best.pt","top1":0.88214,"best_epoch":98,"sec":2718.0}
@@{"t":"error","msg":"RuntimeError: ..."}
```

- 事件由 Ultralytics 的训练回调在 epoch 结束时触发，`loss` 取 `train/loss`，`top1/top5` 取验证集指标；
- 同时保留对 `runs/<name>/results.csv` 的兜底读取：若某版本回调未触发，Qt 端按行轮询仍能补齐曲线点；
- `done` 事件的 `best`、`top1` 用于写入 `train_record`（状态、Top-1、最佳权重路径）。

---

## 3. 量化进程 `qt_quantize.py`

启动参数：`--pt <best.pt>`、`--out <models 目录>`、`--imgsz 224`、`--calib 100`、`--samples 100`（本次实验实际使用校准 64 张、抽检 60 张，通过界面调用时传入）。

```
@@{"t":"stage","name":"export","msg":"加载 PyTorch 权重..."}
@@{"t":"stage","name":"export","msg":"torch.onnx.export (opset 13) ..."}
@@{"t":"progress","name":"calib","cur":10,"total":64}
@@{"t":"stage","name":"quant","msg":"ONNX Runtime 静态 INT8 量化（QDQ, per-channel）..."}
@@{"t":"stage","name":"eval","msg":"验证集精度对比中..."}
@@{"t":"done","fp32":".../models/mineral_fp32.onnx","int8":".../models/mineral_int8.onnx","fp32_mb":6.18,"int8_mb":1.8,"acc_fp32":0.92,"acc_int8":0.92,"ms_fp32":13.1,"ms_int8":11.5,"samples":100,"calib":100}
@@{"t":"error","msg":"..."}
```

`done` 事件字段与 `quant_record` 表字段一一对应，同时写入 `models/quant_report.json` 供后续查看。

---

## 4. Qt 侧实现要点

- `PyWorker`（`qtapp/pyworker.*`）：封装 `QProcess`，负责设置程序/工作目录/参数、逐行读取 stdout 并按 `@@` 前缀分成“协议消息”和“普通日志”两个信号，stderr 全部进日志；
- `ServiceHub`（`qtapp/servicehub.*`）：持有常驻推理服务 `PyWorker`，维护请求 id 与回调的映射，向上层提供 `requestPredict(backend, image, top)`、`isReady()` 等接口，并把训练/量化事件转发到对应页面；
- 页面只订阅信号、不直接碰 `QProcess`，因此界面线程不会被阻塞；窗口关闭时先发 `{"cmd":"quit"}` 再终止进程。
