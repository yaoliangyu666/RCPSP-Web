# PSPLIB 基准实例

本目录包含 PSPLIB 标准实例，以及论文已发布的最优/最好已知工期表。

| 目录 | 数量 |
|---|---|
| `30task/` | 480 |
| `60task/` | 480 |
| `90task/` | 480 |
| `120task/` | 600 |

`j30opt.sm`、`j60hrs.sm`、`j90hrs.sm`、`j120hrs.sm` 是已知最优/最好工期表，供 `rcpsp.domain.psplib_known_best` 查询；`j301_1.sm`、`j1201_1.sm` 是单实例样例。

## 来源与引用

- PSPLIB — A Library for Project Scheduling Problems
- R. Kolisch and A. Sprecher, *PSPLIB — A Library for Project Scheduling Problems*, 1996
- <https://www.om-db.wi.tum.de/psplib/>

这些文件用于研究与教学；如再分发，请保留来源和引用信息。

## 替换或扩展数据集

默认直接读取本目录。需要换成其他版本时，设置环境变量 `RCPSP_PSPLIB` 指向包含 `30task/`、`60task/`、`90task/`、`120task/` 的根目录，启动服务后到「实例库」点「重新扫描目录并入库」。

`.sm` 文件按原始字节保存（`.gitattributes` 里设置了 `*.sm -text`），避免换行转换改变基准数据。
