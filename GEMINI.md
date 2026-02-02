# html-to-svg プロジェクト開発メモ

このドキュメントは、Gemini CLI がプロジェクトのビルド環境の構築、警告の修正、およびメンテナンスを行うためのガイドラインをまとめたものです。

## プロジェクト概要

HTML を解析し、Cairo と FreeType を使用して SVG 形式にレンダリングする C++ アプリケーションです。

- **主要コンポーネント:**
  - `litehtml`: HTML/CSS 解析エンジン。
  - `Cairo`: ベクターグラフィックスライブラリ。
  - `FreeType`: フォントレンダリングエンジン。
  - `Gumbo`: HTML5 パーサー。
  - `Satori`: 本プロジェクトのコアロジック（`src/satori.cpp` 等）。

## ビルド環境 (Windows)

- **コンパイラ:** MSVC (Visual Studio 2022 以降を推奨)
- **規格:** C++17
- **CMake:** 3.15 以上
- **ランタイム:** 静的リンク (`/MT` / `/MTd`) を強制。

## ビルド手順

ビルドディレクトリを作成し、CMake で構成・ビルドを行います。

```powershell
# ビルドディレクトリの作成と構成
if (!(Test-Path build)) { mkdir build }
cd build
cmake ..

# ビルドの実行
cmake --build . --config Debug
```

## 実施した主な修正と設定

### 1. ビルド設定の最適化 (CMakeLists.txt)

- **静的ランタイムの強制:** `CMAKE_MSVC_RUNTIME_LIBRARY` を使用して、すべての依存ライブラリと実行ファイルを `/MT` (Release) または `/MTd` (Debug) で統一。
- **UTF-8 の強制:** `/utf-8` オプションを追加し、日本語環境等での文字化けや警告を防止。
- **警告の抑制:** 動作に影響のないサードパーティライブラリ（Gumbo, Cairo）特有の警告を抑制。
  - `wd4267`, `wd4244`: 型変換 (`size_t` から `int` 等)
  - `wd5286`, `wd5287`: Cairo 内の列挙型変換
  - `wd4311`, `wd4312`: ポインタの切り捨て・拡張
  - `wd4819`: コードページに関する警告

### 2. ソースコードの修正 (src/)

- **型変換の明示:** `litehtml::pixel_t` (float) と `int` / `double` の間での暗黙の変換による警告を、明示的なキャスト (`(pixel_t)`) を追加することで解消。
- **`emplace_back` の初期化:** `std::vector::emplace_back` でのリテラル `0` 使用時に発生する曖昧さ回避のため、型を明示。

### 3. Cairo ライブラリの調整

- **`CAIRO_WIN32_STATIC_BUILD`:** Windows での静的リンクを正しく行うために定義。
- **`/FS` オプション:** 並列ビルド時の PDB ファイルアクセス競合を回避。

## メンテナンス時の注意

- サードパーティ製ライブラリ（`src/libs/litehtml`, `cairo/`, `gumbo-parser/`）のコードを直接修正する場合は、最小限にとどめ、可能な限り CMake の `target_compile_options` で警告を制御すること。
- 新しい依存関係を追加した際は、必ず `/MT` リンカ設定が継承されるか確認すること。
- **一時ファイルは `tmp` フォルダに作成すること。**
- 生成した SVG を元の HTML とブラウザで比較し、再現性を高める
