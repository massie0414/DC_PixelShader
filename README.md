# Dreamcast で試すピクセルシェーダー

トーラス（ドーナツ形）を使って、三角形の内側で補間された属性（UV・法線・位置）をピクセルシェーダーが受け取り、テクスチャと点光源の情報からそのピクセルの色を計算する様子を確認できるサンプルです。Dreamcast の PowerVR2 はプログラマブルなピクセルシェーダーを搭載していないため、ラスタライズと C 関数 [`pixel_shader()`](pixel_shader.c) を SH-4 で実行し、描いた 320 × 240 の画像をテクスチャとして PowerVR2 に表示させています。

![Flycast で pixel_shader.cdi を起動した画面](preview.jpg)

## ビルドと起動

`C:\DreamSDK` の KallistiOS 2.3.0 と SH-4 GCC 13.2.0 でビルドしました。テクスチャはプログラムで生成するので、画像ファイルや ROM ディスクは不要です。PowerShell で次のコマンドを実行します。

```powershell
Set-Location C:\apps\DC_PixelShader
.\build.bat
```

| 出力ファイル | 使い方 |
| --- | --- |
| `pixel_shader.elf` | Flycast で直接開くか、実機の dcload に dc-tool で転送します。 |
| `pixel_shader.cdi` | Flycast で開けるセルフブート用ディスクイメージです。実機では MIL-CD 対応本体と、CDI 形式に対応した書き込み環境で作成した CD-R が必要です。 |

DreamSDK Shell では、プロジェクトのフォルダーで `make` を実行すると ELF を生成します。`make cdi` で CDI まで生成し、dc-tool の接続設定が済んでいれば `make run` で ELF を実機に転送できます。

## 操作

コントローラーを接続しなくてもアニメーションが始まります。黄色い点が点光源で、トーラスの手前を回ります。

| Dreamcast | Flycast の標準キー | 効果 |
| --- | --- | --- |
| 十字キー左右 | ← → | 表示モードを PER PIXEL → PER VERTEX → UV → NORMAL の順に切り替えます。 |
| A | X | テクスチャの読み出しを切り替えます。オフにすると灰色の素材になります。 |
| B | C | 拡散反射（環境光と光源による明暗）を切り替えます。オフにするとテクスチャの色がそのまま出ます。 |
| X | S | 鏡面反射（ハイライト）を切り替えます。 |
| Y | D | 時間を一時停止、または再開します。 |
| START | Enter | プログラムを終了します。 |

| 表示モード | ピクセルシェーダーが出す色 |
| --- | --- |
| PER PIXEL | 補間された法線と位置から、ピクセルごとに照明を計算します。 |
| PER VERTEX | 頂点で計算済みの明るさを補間した値を使います。PowerVR2 のグーローシェーディングと同じ考え方で、ハイライトがにじんだり欠けたりします。 |
| UV | 補間された UV の小数部を赤と緑で表示します。 |
| NORMAL | 補間された法線の向きを RGB で表示します。 |

A・B・X は PER PIXEL と PER VERTEX で使う項目なので、UV と NORMAL では暗く表示されます。Y で一時停止してから十字キーで PER PIXEL と PER VERTEX を切り替えると、同じ時刻のハイライトを比べられます。

画面右上の `SHADED` は、そのフレームで `pixel_shader()` を呼んだ回数です。深度テストで隠れると分かったピクセルではシェーダーを呼ばないので、トーラスの見え方によって変わります。

## 処理の流れ

GPU のパイプラインと同じ順に、1 フレームを SH-4 で描いてから PowerVR2 に渡します。

```
vertex_shader()          raster_triangle()            pixel_shader()             main.c
頂点を画面に投影し、 →  三角形の内側のピクセルで  →  テクスチャと光源から  →  320×240 の画像を
属性をそろえる           属性を補間する               色を計算する               2 倍で表示する
（scene.c）              （raster.c）                 （pixel_shader.c）          （PowerVR2）
```

## コードを読む順番

1. [`pixel_shader.h`](pixel_shader.h) の `Varyings` が、三角形の内側で補間されてピクセルシェーダーに届く属性です。`Uniforms` は光源やカメラの位置など、1 フレームの間すべてのピクセルで共通の値です。GLSL の varying と uniform に相当します。
2. [`scene.c`](scene.c) の `vertex_shader()` が、輪に沿って 32、断面で 16 に分割した 561 個の頂点それぞれについて位置と法線をワールド空間へ回し、透視投影で画面上の位置と `1 / w` を求めます。PER VERTEX モードでは、照明の計算 `light_point()` をここで呼びます。
3. [`raster.c`](raster.c) の `raster_triangle()` が、各属性について画面上の X・Y 方向の傾きを求め、ピクセルの中心が三角形の内側に入る範囲を 1 行ずつ処理します。透視補正のため、`1 / w` と「属性 / w」を画面上で線形に補間し、ピクセルごとに `w` を掛けて元の値に戻します。深度テストに通ったピクセルだけ `pixel_shader()` を呼び、返った色を 4 × 4 のディザで RGB565 にして書き込みます。
4. [`pixel_shader.c`](pixel_shader.c) の `pixel_shader()` が本題です。`texture_sample()` で UV の位置のテクセルを読み、`light_point()` で拡散反射（ランバート）と鏡面反射（ブリン・フォン）を求め、「テクスチャ × (環境光 + 拡散光) + 鏡面光」で色を決めます。法線は補間で長さが 1 より短くなるので、最初に正規化し直します。
5. [`main.c`](main.c) が毎フレーム `scene_render()` を呼んだあと、`pvr_wait_ready()` と `pvr_wait_render_done()` で PowerVR2 が前のフレームを描き終えるのを待ってから、`pvr_txr_load()` で画像をテクスチャへ転送します。幅 320 は 2 のべき乗ではないため、ストライド指定のテクスチャ（`PVR_TXRFMT_X32_STRIDE`）として画面全体に貼ります。操作表示は [`hud.c`](hud.c) に分けています。

ハイライトの鋭さは `light_point()` の 2 乗の回数（6 回で 64 乗）、光源の色と環境光は `pixel_shader.c` の `LIGHT_COLOR` と `AMBIENT` で変えられます。`scene.c` の分割数 `SEG_U`・`SEG_V` を減らすと、PER VERTEX との差がさらに大きくなります。別のシェーダーを試すときは、`pixel_shader()` と同じ型の関数を書き、`scene_render()` で `raster_triangle()` に渡します。

## 性能について

ピクセルごとの計算をすべて SH-4（200 MHz）で行うため、320 × 240 で描いて 2 倍に拡大しています。Flycast では 1 フレームに約 1.6 万～ 1.8 万回 `pixel_shader()` を呼び、約 25 ～ 30 FPS でした。Flycast は SH-4 の実行時間を正確には再現しないので、実機の速度は異なる可能性があります。正規化に使う `1 / √x` は SH-4 の `FSRRA` 命令（KOS の `frsqrt()`）で求め、ピクセルごとに実行される `raster.c` と `pixel_shader.c` は `-O3` でビルドしています。

このサンプルはトーラスが常にカメラの前にあるので、汎用のクリッピング処理を省いています。カメラの近くを横切るモデルに応用する場合は、透視除算の前に三角形をクリップし、新しい頂点の属性も補間してください。

## 動作確認

Flycast で ELF と CDI の両方を起動し、4 つの表示モード、A・B・X・Y の切り替え、START での終了を確認しました。ボタン操作は Flycast のウィンドウにキー入力を送って確認しました。描画を担当する `scene.c`・`raster.c`・`pixel_shader.c` は KOS に依存しないので、PC 上でもコンパイルして各モードの出力画像を確認しました。Dreamcast 実機での動作は未確認です。
