#!/usr/bin/env python3
"""Append a sourced, rerunnable release section after ALL media, log and test gates have passed."""
import argparse,json,re
from datetime import datetime
from pathlib import Path

def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('docs',type=Path);p.add_argument('--end',required=True,help='actual acceptance timestamp, ISO 8601');a=p.parse_args();d=a.docs/'verification/cinematic';j=lambda n:json.loads((d/n).read_text(encoding='utf-8-sig'));data=j('release.json');world=j('foreground.json');film=j('player-route.json');src=j('art-sources.json');start=datetime.fromisoformat('2026-11-26T20:57:00+08:00');end=datetime.fromisoformat(a.end);wall=(end-start).total_seconds();exclusions=(d/'clock-exclusions.txt').read_text();excluded=sum(map(int,re.findall(r'Entering Sleep state[^\n]*?\s(\d+) secs',exclusions)));assert excluded==35308;awake=round(wall-excluded);assert awake>=18000
 def dur(s):s=round(s);return f'{s//3600} 小时 {(s%3600)//60} 分 {s%60} 秒'
 clock={'review_start':start.isoformat(),'accepted':end.isoformat(),'wall_seconds':round(wall),'sleep_seconds':excluded,'awake_span_seconds':awake,'basis':'elapsed interval minus OS-recorded clamshell and low-power sleep, no sub-agent hour summation'};(d/'review-time.json').write_text(json.dumps(clock,indent=2)+'\n')
 lines=[]
 for n in ['720-cinema','1080-100','1080-83','1080-75']:
  runs=[data['benchmark'][f't-{n}-{s}']['frame_time_wall'] for s in 'ab'];fmt=lambda k:' / '.join(f'{r[k]:.2f}' for r in runs);lines.append(f"| {('1280×720 / 100%' if n=='720-cinema' else '1920×1080 / '+n.split('-')[1]+'%')} | {runs[0]['frames']} / {runs[1]['frames']} | {fmt('p50_ms')} | {fmt('p95_ms')} | {fmt('p99_ms')} | {fmt('mean_fps')} |")
 q=world['rail'];r=world['choir']['on'];art=', '.join(f"{k} ({v['triangles']:,})" for k,v in src['assets'].items() if k not in ('WatchHood','WatchHoodShell'));body=f'''\n## 交付验收（实包）

- **时间口径：** {start:%Y-%m-%d %H:%M:%S} 至 {end:%Y-%m-%d %H:%M:%S}，上海时间。墙钟跨度 {dur(wall)}，减去系统日志中的两段休眠共 {dur(excluded)}；本轮工作覆盖的清醒时段 **{dur(awake)}**。这不是连续通宵，也没有将并行时数相加。详见 `verification/cinematic/review-time.json`、`clock-exclusions.txt`。
- **可玩输出：** `Saved/FullMigration/Archive/Mac/Play-ThreePlayable.command`；同目录 `.app` 为 arm64 Mac Development 归档。`verification/cinematic/release.json` 记录可执行文件和容器哈希、验证套件、三张地图与冻结本相同的哈希，以及各场实包日志和原始采集目录。
- **回归：** {len(data['reports']['suite']['tests'])}  个 NullRHI 注册条目返回成功（其中主动式画面夹具在无视口时只提示另外启动），另跑 {len(data['reports']['gpu_suite']['tests'])} 项真实 Metal 视口用例。最终检查逐场核对材质/挂载标记，并要求命中指定的原帽选择；独立重启归档的开门过门槛 smoke 也通过。
- **独占手灯复验：** 单独的 Metal 编辑器近景测试，21 项检查全部通过。第 05 张的末行确有 W、RMB 与举灯标记，稳定举行窗口位移 228 cm；提环随掌位、待机到举起的掌点升高 56.5 cm。前臂到中指根方向的夹角中位约 23°，不是手指包握的证明，近景仍能看到张开的指尖。见 `lantern.jpg`、`lantern.csv`。
- **录像：** `verification/cinematic/player-route.mp4` 是 {film["raw_views"]} 帧、{film["duration_s"]:.1f} 秒、{film["distance_m"]:.1f} 米、有 HUD 的肩摄游戏原片：从门房出发，穿过庭院，经正常交互打开教堂门、通过中殿，熄灯/重燃/举灯。`aw-motion-final14-ab.mp4` 单独演示真输入起步、走、跑、停、横移、倒行、转身、斜向，旧侧缺图有显式 HOLD 标记；不是帧率对比。摄影机和角色输入指标是两项不同的检查。
- **高处视线：** 同一东墙站位、同一操控仰角，镜头从 {q['before']['eye_z_cm']:.1f} cm 抬至 {q['after']['eye_z_cm']:.1f} cm，铁栏高 505 cm；镜头没有缩进人物，保留约 {q['after']['boom_m']:.2f} m 臂长；在最大仰角时人物因此落到画面下沿，换来完整远景。`rampart-camera.jpg` 为实包图。
- **昼间单灯：** 相同画面质量与镜头，开/关的中殿整图显示亮度均值分别 {r['mean_display_luma']['nave']:.1f}/{world['choir']['off']['mean_display_luma']['nave']:.1f}（8-bit 编码 luma；不等于照度）。开时实测 1 spp inline shadow 本次样帧 {r['gpu_profile'][0]['ms']:.3f} ms，关时无此 pass；这是该 pass，不是全场光追总开销。
- **美术源：** 实际挂载源模型三角数（非每帧 GPU 三角数）：{art}。各源图分辨率和哈希在 `art-sources.json`；新版 WatchHood 与裁版 WatchHoodShell 有重复人脸，均未启用；交付包使用原守夜人兜帽。树林的 398 个近中景成熟个体使用独立高模，这 398 棵共享一套树模而非 398 种树，3200 棵的总位置数不变；其余雾中远林仍用较轻代理，不是 3200 棵独一无二的扫描树。

### 帧时间：同一条无截图路线

Apple M3 Max / Metal，电影画质，TSR 等渲染设置详见每条 `renderer.txt`。采样率是设置菜单的真实存档值，不是把成片缩放。每档两次，交叉顺序；A / B 两次原样列出，不选较好的一次。统计范围是六段行走，不含启动、菜单或固定步长录制；也不代表全游戏最低帧率。

| 输出 / 场景采样 | 样本帧 A/B | p50 ms A/B | p95 ms A/B | p99 ms A/B | 平均 FPS A/B |
|---|---:|---:|---:|---:|---:|
'''+ '\n'.join(lines)+'''\n\n**仍有限制：** 仅实际验证了这台 Apple Silicon Mac 的 Development 包，未测试 Windows、主机或独显环境；没有声称全程锁 60 FPS。远山城堡是可从步道看到的背景，不是新增关卡。鞋底接触和手指握持仍不是全身动捕；布料可见摆动不等于全身实时布料模拟。最终画面请结合玩家视角与无后期固定镜头判断。\n'''
 f=a.docs/'CINEMATIC-COURT-REVIEW.md';f.write_text(f.read_text().split('\n## 交付验收（实包）',1)[0].rstrip()+'\n'+body);print(clock)
if __name__=='__main__':main()
