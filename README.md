
# ComfyUIPlugin - クリスタ用 画像生成プラグイン

クリスタのフィルターとして動作する画像生成プラグインです。ComfyUI経由です。

v0.6.0では、Generate／Nano Banana Generateの操作性とエラー処理を改善しました。<br>
Setting変更時のPrompt保持と既定Prompt読込の切替、参照画像の初期値 `(no image)` に対応しました。<br>
16px／32px単位の任意の領域調整を追加し、除外した右端・下端は元画像のまま保持します。<br>
通信・出力のエラー処理、原因別の案内、空subfolderからの画像取得を改善しました。<br>


## 注意

このプラグインは開発中のものです。<br>

(fork元の開発者様が)問い合わせたところオープンソースでの開発が「SDKの使用許諾条件を満たさない」との回答を頂きましたので、公式のSDKを使用せずに開発しています。<br>
その為、プラグインとしての動作に対して保証やサポートをすることはできません。<br>
あくまで自己責任でのご使用をお願いします。<br>
<br>
また、本プラグインはComfyUIのAPIと連携が必須です。<br>
ComfyUIにアカウント登録してNanoBanana（有料）等を利用するか、GPUが必要なローカル生成を実行するかのいずれかが前提となります。<br>
ComfyUIでできない画像生成は、本プラグインを導入しても実行できないため、ご注意ください。<br>
あくまでもComfyUIと（多少）便利に連携するためのプラグインのため、 **本プラグイン自体に生成機能はない** ことはご認識ください。<br>
<br>

* ComfyUIはオープンソースソフトウェアです。
* 「Gemini」は、Google LLCの登録商標です。「Nano-Banana」もGoogleにて商標登録されている可能性があります。
* 「Seedream」は、中国のByteDanceによって開発された生成AIモデルです。商標登録されている可能性があります。
* 「Qwen」は、中国のアリババ社によって開発された生成AIモデルです。商標登録されている可能性があります。
* 「FLUX（※FLUX.1）」は、Black Forest Labsによって開発された生成AIモデルです。商標登録されている可能性があります。
* 生成された画像の利用については、それぞれの生成AIのモデルの規約に従ってください。
* 「CLIP STUDIO」は株式会社セルシスの商標または登録商標です。

## 使用方法

使用イメージは[Xのポスト](https://x.com/potechi_takusan/status/1976281630278029393) を参照してください。
<br>
インストールの全体の流れは [【クリスタ×ComfyUI】v0.5.1対応版！ ComfyUIPluginをWindows 11にインストールする手順](https://note.com/potechi_takusan/n/nd5617c21078d) を参照してください。<br>
（ご注意）このgitリポジトリは、ComfyUIのcustom_nodeにclone **するものではありません** 。Releaseページからzipをダウンロードしてご利用ください。<br>
<br>
以下はざっくりした説明です。<br>
<br>
[リリースページ](https://github.com/potechitakusan/ComfyUIPlugin/releases) から最新バージョンをダウンロードしてください。<br>
展開したフォルダの「ComfyUIPlugin_install.bat」を実行してください。ComfyUI のセットアップ方法を選択した後、プラグイン本体・サンプルワークフロー・input 用画像を必要な場所へコピーします。<br>
<br>
初回は後述のComfyUI関連セットアップも実施してください。<br>
<br>
フィルタ自体は、クリスタを起動するとメニューの「フィルター(I)」の所に「ComfyUI API(X)」という項目が増えてるので、そこからご使用ください。<br>
v0.3.0 以降は、通常のワークフロー用の「Generate」と、Nano Banana 用の「Nano Banana Generate」が別フィルタとして表示されます。Nano Banana のワークフローを使用する場合は「Nano Banana Generate」を選択してください。<br>
<br>

## ComfyUI関連セットアップ

### ComfyUIインストール

本プラグインは、CLIP STUDIO PAINT EX で動作するプラグインのプログラムから、ComfyUIのAPIを呼び出して画像生成し、生成結果をレイヤー画像から置き換えるフィルタです。<br>
このため **ComfyUIインストールは必須** です。<br>
また、ComfyUIを多少でも使い慣れていないと、フィルタで何をできるか理解が困難であると想定されます。<br>
このため、まずはComfyUIをある程度使ってみることを推奨します。<br>

インストールは以下のサイト（外部リンク）などを参照ください。<br>

[【Stable Diffusion】ComfyUIのインストールと使い方！Windows編](https://note.com/aiaicreate/n/n0bb6c5b8bfa2)<br>

起動したら、ブラウザのURL（通常は http://127.0.0.1:8188/ ）をメモしてください。<br>

また、インストール後のComfyUIの「input」フォルダに、以下の名前の画像（内容は任意）を入れてください。動作確認で利用します。<br>

temp_img_req_yyyyMMddhhmmss.png  ※ポーズ指定用の画像。3Dのポーズ画像など。<br>
temp_subimg_req_yyyyMMddhhmmss.png  ※キャラクター指定用の画像。自分で描いたキャラクターのAポーズの画像など。<br>
empty.png  ※サブ画像を送信しないテンプレートのプレースホルダー。リリースに同梱されている `input/empty.png` をコピーしてください。<br>
<br>

### ComfyUIの動作確認

`examples` 直下の JSON をComfyUIの画面にドラッグ＆ドロップします。リリースの `input/*.png` を ComfyUI の `input` フォルダへコピーすると、サンプルに設定済みの画像で試せます。Load Image で手元の画像にも差し替えられます。

| サンプル | ワークフロー | 実行に必要なもの |
| --- | --- | --- |
| P-H3 → Krea 2、単体のポーズ保持 | `ccp_ph3_krea2_preserve.json` | P-Image-OSSとKrea 2 Turbo |
| P-H3 → Krea 2、深度でポーズ保持 | `ccp_ph3_krea2_depth_control.json` | 上記に加え、Depth Anything 3 SmallとKrea 2深度ControlNet |
| P-H3 → Krea 2、二人が重なるポーズ | `ccp_ph3_krea2_two_figures.json` | P-Image-OSSとKrea 2 Turbo |
| Qwen Image Edit 2511 | `ccp_qwen_image_edit_2511.json` | Qwen 2511 GGUF、Lightning LoRA、ComfyUI-GGUF、comfyui_controlnet_aux |
| Masked Qwen Image Edit 2511 | `ccp_Masked_Qwen_Image_Edit_2511.json` | Qwen 2511 FP8、Lightning LoRA、LanPaint、RealESRGAN |
| FLUX.1 Kontext Dev | `ccp_flux_kontext_dev.json` | Kontext FP8、CLIP-L、T5-XXL、FLUX VAE |
| Nano Banana、Nano Banana Pro | `ccp_api_google_gemini_image.json`、`ccp_api_google_gemini_image_pro.json`、`ccp_api_google_gemini_image_pro_8inputs.json` | ComfyUI Partner Nodes（有料） |
| Seedream 5 Pro、4入力 | `ccp_api_bytedance_seedream5.json` | Seedream Imageノード（`ByteDanceSeedreamNodeV3`）、ComfyUI Partner Nodes（有料） |

有料のサンプルの利用条件は、ComfyUIのガイドを参照してください。 [ComfyUIのユーザー設定](https://docs.comfy.org/interface/user)

P-H3 → Krea 2の3件も、共通のキャンバス用サンプル `temp_img_req_yyyyMMddhhmmss.png` を初期値に使います。クリスタの3Dデッサン人形の構図で試す場合は、ラスタライズした画像を Load Image で選びます。絵柄LoRAはバイパス済みで、Krea 2のDenoise初期値は `0.35` です。

人物を変えるには、ComfyUIでは `Character description (P-H3 and Krea 2)`、クリスタでは Generate の `Prompt` を編集します。同じ人物指定がP-H3とKrea 2の両方に届きます。二人用では `Front left: ... Rear right: ...` のように、画面内の位置と人物の外見を組にして書きます。

この3件をCCP API Exporterで再書き出しする場合は、`Prompt` に `Character description (P-H3 and Krea 2)` を指定します。

- `models/diffusion_models` に `p-image-oss_w4a8.safetensors` と `krea2_turbo_fp8_scaled.safetensors` を置きます。
- `models/text_encoders` に `p-image-oss_text_encoder_w4a8.safetensors` と `qwen3vl_4b_fp8_scaled.safetensors` を置きます。
- `models/vae` に `p-image-oss_vae_int8_convrot.safetensors` と `qwen_image_vae.safetensors` を置きます。 [P-Image-OSSの重み](https://huggingface.co/PrunaAI/P-Image-OSS-Comfy) · [Krea 2の重み](https://huggingface.co/Comfy-Org/Krea-2)
- 深度版は `models/geometry_estimation` に `depth_anything_3_small.safetensors`、`models/loras` に `depth-control-lora.safetensors` を置き、専用カスタムノードを導入します。 [Depth Anything 3](https://huggingface.co/Comfy-Org/Depth-Anything-3) · [深度ControlNetの重み](https://huggingface.co/Patil/Krea-2-depth-controlnet) · [カスタムノード](https://github.com/facok/comfyui-krea2-controlnet)

Masked Qwen はPNGの透明部分を編集します。ComfyUIでは、Load Image の Mask Editor で編集範囲を塗って保存してから実行します。透明部分のあるPNGも使えます。クリスタから使う場合はキャンバスで範囲を選択し、Generate の「選択範囲の外接矩形をマスクにしてレイヤー全体を送信」をオンにします。

FLUX.1 Kontext Dev のサンプルは `flux1-dev-kontext_fp8_scaled.safetensors` と `t5xxl_fp8_e4m3fn_scaled.safetensors` を使います。 [FLUX.1 Kontext Dev の重み](https://huggingface.co/Comfy-Org/Flux-1-Kontext-Dev)

### サンプルのテンプレートをプラグインから使う

`examples/template/template_*.json` は上表のプラグイン用API JSONです。Windowsの配布物には `examples/template` が入っています。macOSで `release.sh` から作った配布物を使う場合は、インストール前にリポジトリの `examples/template` を配布物の `examples` 直下にコピーします。インストーラーがそこからプラグインのフォルダへコピーします。

手動で追加する場合は、プラグインのフォルダにJSONをコピーして `ComfyUIPlugin.ini` の対応する設定を入れ、クリスタの Generate から選びます。サブ画像のあるテンプレートでは、クリスタの画面で必要な参照を指定してください。Picture 5〜8を使うNano Banana Proの8入力版は、Nano Banana Generateで開きます。

### ComfyUI CCP API Exporter（推奨）

[ComfyUI CCP API Exporter](https://github.com/potechitakusan/ComfyUI_CCP_API_Exporter) は、ComfyUIPlugin 用の API JSON を出力するための ComfyUI フロントエンド拡張です。ワークフロー画面上の値を変更せずに、キャンバス・SubImage・Prompt・Negative Prompt・num1〜num3・出力保存先を選択して、ComfyUIPlugin 用のマーカーへ置換した API JSON をダウンロードできます。

`ComfyUI/custom_nodes/ComfyUI_CCP_API_Exporter/` に Exporter のフォルダを配置して ComfyUI を再起動した後、対象ワークフローのキャンバスを右クリックし、`Export API JSON for CCP` を選択してください。`Output Save Image` は必ず選択し、必要な項目を指定して `Export` をクリックします。ダウンロードした JSON を ComfyUIPlugin のフォルダに配置して利用してください。

以下は Exporter を使わずに手作業で API JSON を作成する場合の手順です。
修正が終わったら、左上のメニュー の 設定 >> 開発者モードをON にしたのち、
左上のメニュー の 設定 >> File >> エクスポート（API） でjsonファイルをダウンロードします。
ダウンロード後、ファイル名の先頭の「ccp_」を「template_」に変更してから、以下のComfyUIPluginフォルダに格納します。
バージョンが「1.10.13」以降の場合のフォルダは以下です。

%USERPROFILE%\AppData\Roaming\CELSYSUserData\CELSYS\CLIPStudioModule\PlugIn\PAINT\ComfyUIPlugin

バージョンが「1.10.13」以前の古い場合のフォルダは以下です。

%USERPROFILE%\Documents\CELSYS\CLIPStudioModule\PlugIn\PAINT\ComfyUIPlugin

ファイルエクスプローラーのアドレスバーに入力すると移動できます。
以降、「ComfyUIPluginのフォルダ」と記載した場合はこのパスを開いてください。

### ComfyUIPluginの設定ファイル（UserSetting.ini）の修正

ComfyUIPluginのフォルダの `UserSetting.ini` を開き、`[COMMON]` セクションのコメントを外して以下を設定します。（行頭の `;` を削除してください）

    server_address = "http://127.0.0.1:8188"
    api_key = "comfyui-xxxx"

http://127.0.0.1:8188 の部分は、ComfyUIを起動して開いたブラウザのURLを入力してください。
comfyui-xxxx の部分は、ComfyUIで発行したAPIキーを入力してください。

`ComfyUIPlugin.ini` は配布時の既定値が記載されており、アップデート時に上書きされます。個別の調整やプリセット追加は `UserSetting.ini` に記載してください。

### Windows画像変換が失敗した場合（Pythonによる画像変換を利用）

通常、画像のPNG/BMP変換はC++からWindows標準のWICを利用して実行するため、Pythonの設定は不要です。

`debuglog.txt`に次のようなメッセージが出た場合、Windows標準の画像変換に失敗しています。

    IMAGE_CONVERSION_WIC_FAILED: PNG to BMP (...)

または

    IMAGE_CONVERSION_WIC_FAILED: BMP to PNG (...)

この場合は、Python（Pillow）による画像変換へ切り替えてください。

1. ComfyUIPluginフォルダの`UserSetting.ini`を開き、`[COMMON]`セクションへ以下を追加します。

       use_python_image_conversion = "true"

2. ComfyUIPluginフォルダの`png_to_bmp.bat`と`bmp_to_png.bat`を開き、先頭のPATHをPython環境に合わせて設定します。

       set path=C:\【ComfyUIのインストールフォルダ】\python_embeded;%path%

   StabilityMatrixの場合は、例えば以下のように設定します。

       set path=C:\【StabilityMatrixのインストールフォルダ】\Packages\ComfyUI\venv\Scripts;%path%

3. CLIP STUDIO PAINTを再起動し、再度フィルターを実行します。

Python画像変換を利用している場合に`debuglog_py.txt`へ`python.exe が存在しません`などのエラーが出た場合は、上記のPATH設定と、Python環境にPillowが入っていることを確認してください。

Windows標準の変換へ戻す場合は、`UserSetting.ini`の`use_python_image_conversion`を`false`にするか、該当行を削除します。

### キャラクター参照用の画像の保存

ComfyUIPluginのフォルダの下に SubImage というフォルダを作成します。
その中に、キャラクターの特徴がわかるpngファイルを保存してください。
※NanoBananaに渡すことになるため、ご自身で作成した画像であることを推奨します。

## 利用手順

CLIP STUDIO PAINT EX を開きます。
キャンバスサイズは長辺1280px程度を推奨します。

### Nano-Banana呼び出し

3D人形などを利用し、キャラクターのポーズを決めます。
そのレイヤーが表示されている状態から、メニュー >> レイヤー >> 表示レイヤーのコピーを統合 を指定してラスターレイヤーを作成します。
フィルタ >> ComfyUI API >> Nano Banana Generate にてフィルタ画面を開き、Setting: が「Google Gemini Image(Nano-Banana)」であることを確認してOKを押下します。
画像生成が成功した場合、レイヤーが生成後の画像に置き換わります。

### Qwen Image Edit 呼び出し

NanoBananaの場合と同じ操作で、Setting: にて「Qwen Image Edit 2511」または「Masked Qwen Image Edit 2511」を指定してOKを押下します。
画像生成が成功した場合、レイヤーが生成後の画像に置き換わります。
3D人形は、顔や体がのっぺりした人形だとポーズとして認識されない可能性があるため、他のキャラクターや実写画像でも試してください。
ComfyUIのinputフォルダに真っ黒な画像が出力されている場合、ポーズ認識に失敗しています。成功の場合はカラフルな線の画像が出力されます。

### FLUX Kontext Dev呼び出し

NanoBananaの場合と同じ操作で、Setting: にて「FLUX Kontext Dev」を指定してOKを押下します。
画像生成が成功した場合、レイヤーが生成後の画像に置き換わります。
このワークフローは線画変換です。

### 生成AIへのINPUT／OUTPUTについて

本プラグインは、ComfyUIのワークフローに、画像を1～2個と、生成のためのプロンプトを設定して生成を実行します。
生成された画像をComfyUIから取り出し、フィルタ実行時のレイヤーに上書きします。

画像の１個目は、CLIP STUDIO PAINT EXのキャンバスの選択中のレイヤーです。
キャンバスを矩形選択した場合、選択した範囲のみ生成AIに渡します。
キャンバスが大きい場合、全体を渡すと画像生成に大きく時間がかかったり、クレジットの消費が増えるため、適宜選択して利用してください。

画像の２個目以降は、ComfyUIPluginフォルダの SubImage フォルダに格納したPNGファイルです。
通常の「Generate」フィルタでは SubImage(Picture 2/3/4) を指定できます。`(no image)` を選ぶと該当のサブ画像を送信せずにワークフローを実行します（テンプレート内では `empty.png` を参照します）。
`Google Gemini Image(Nano-Banana)` や `Qwen Image Edit 2511` では主に Picture 2 を使用します。`ByteDance Seedream5 4inputs` では Picture 2～4 を活用してください。
「Nano Banana Generate」フィルタでは Picture 2〜8 まで、最大 7 枚の SubImage を指定できます。`Google Gemini Image(Nano-Banana Pro) 8inputs` のように複数の参照画像を使うワークフローで利用してください。
`FLUX Kontext Dev` のワークフローでは、画像の１個目のみ渡します。

プロンプトは、フィルタのPromptの文章を渡します。
尚、Setting: を切り替えた場合、画面のプロンプト表示は変わりませんが、内部では `ComfyUIPlugin.ini` の既定値に `UserSetting.ini` の上書きを適用した内容が送信されます。
（CLIP STUDIO PAINT EXのフィルタの制限で、プログラム側から表示の更新ができません）
プロンプトを修正する場合は、画面上で文章を修正するか、`UserSetting.ini` の該当セクションで `prompt`／`negative_prompt` を設定してください。
（UserSetting.iniの修正後は、CLIP STUDIO PAINT EXを再起動してください）

## FAQ

### 【初級編】
・まだComfyUIを使ったことがありません。どれが一番手っ取り早いですか？

インストールはポータブル版が楽です。
GPUのメモリが少ない場合は run_cpu.bat で起動し、NanoBanana（Googleのオンラインサービス）を試してみてください。
ローカル環境で生成AIを動作させる場合（QwenImageやFLUX.1の場合）、NVIDIAのGPUが実質的に必須になります。

・ComfyUIのユーザー登録や、クレジットの追加は必須ですか？

NanoBananaなど有料のAPIを利用する場合のみ必須です。ローカル環境での生成では不要です。

・ComfyUIのユーザー登録せずに使える範囲を教えてください。

本プラグインのサンプルでは、QwenImageEdit、FLUX Kontext Devがローカル環境での生成です。

・GPUのメモリの目安は？ どのメーカーのものがあればよいですか？

ローカル環境で生成AIを動作させる場合（QwenImageやFLUX.1の場合）、NVIDIAのGPUが実質的に必須になります。
本プラグインの開発者は、16GBのGPU（GeForce RTX 4070 Ti SUPER）を利用しています。

・ComfyUIのユーザー登録もせず、GPUもなしで使える方法はありますか？

生成AIは、なんだかんだお金がかるんですよね。

・macOSには対応していますか？

macOS 向けのビルドは `forMac/build.sh`、インストールは `forMac/install.sh` を利用します。ただし実機での動作確認はまだ完了していないため、現時点では試験的な対応です。

・フィルタ実行したらなんか画面がチカチカします。あと動作中に画面クリックすると「応答を待ちますか？」みたいな画面が出ます。

手抜き実装のため、今動いているかを出すためにサブ画面が出たり消えたりします。
初期設定では待ち時間を最大90秒で設定しています。Ｘでも見ながら気長に待ちましょう。

・CLIP STUDIOで画像編集する際のキャンバスはどれくらいの大きさに対応していますか？

目安は長辺1280pxぐらいだと思います。
生成AIに渡す画像が大きいと、クレジットの消費が増えたり生成時間が長くなったりします。
キャンバス自体が大きい場合は、ラスターレイヤーを矩形選択してからフィルタ実行すれば、生成AIには選択した範囲のみ渡せます。

・SubImageフォルダの画像は必須ですか？

本プラグインのサンプルでは、NanoBanana、Qwen Image Edit 2511ではPicture 2が必須です。`ByteDance Seedream5 4inputs` では Picture 2～4 を使います。`Nano Banana Generate` では Picture 2〜8 まで指定できます。
一部のワークフローでは `(no image)` を選んでスキップすることもできます。

・SubImageフォルダに画像を置いてもフィルタの画面に表示されません。

画像はPNG形式（拡張子が.png）のみ対応しています。
格納後は、CLIP STUDIO PAINT EX を一度閉じてからもう一度開いてください。

・画像生成は成功した気がするのですが、思ったような生成結果になりません。

画像生成の内容は生成AIのモデル任せのため、同じ入力内容でも結果が違うことがよくあったりします。
いろいろ試してみましょう。

・画像生成は成功した気がするのですが、CLIP STUDIOの画面に表示されません。あと、さっき生成した結果に戻したいです。

生成結果は、ラスターレイヤーの不透明な部分を上書きします。
透明レイヤーの場合は生成されても上書きされないため、白色でもよいので全体に色を塗ってください。

画像の生成結果は、ComfyUIのoutputフォルダの「CLIPSTUDIO_ComfyUI_PLUGIN」に格納されているのでそちらを探してみてください。
生成に90秒以上かかった場合、CLIP STUDIOの画面に出力されません。
どうしても生成に90秒以上かかる場合は、UserSetting.ini の getimage_retry_max_count、getimage_retry_wait_seconds を増やしてみてください。
UserSetting.ini の修正後は、CLIP STUDIO PAINT EX を一度閉じてからもう一度開いてください。

・プロンプトの動きがいまいちおかしい気がします。

v0.6.0では、Setting: を変えたときもPromptと数値を画面表示と同期します。
Promptを保持するか、`ComfyUIPlugin.ini`／`UserSetting.ini` の既定Promptを読み込むかを選べます。
どのような内容がComfyUIに渡されているかは、ComfyUIPluginのフォルダの temp_xxx.xxx ファイルをのぞいてみてください。

・ComfyUIのinputフォルダの画像増えまくってない？

生成の都度で、inputフォルダにファイルが増えます。適宜消してください。

### 【エラー編】
・動きません。何を調べればよいですか？

まずComfyUIPluginフォルダの「debuglog.txt」を確認してください。Python画像変換を有効にしている場合は、「debuglog_py.txt」も確認してください。

・`debuglog.txt`に`IMAGE_CONVERSION_WIC_FAILED`が出ます。

Windows標準の画像変換に失敗しています。READMEの「Windows画像変換が失敗した場合（Pythonによる画像変換を利用）」を参照し、`UserSetting.ini`でPythonを有効にしてから、batファイルのPython PATHを設定してください。

・Python画像変換で`python.exe が存在しません`のようなエラーが出ます。

「Windows画像変換が失敗した場合（Python画像変換を利用）」に記載したPATH設定を確認してください。Pythonを使わない既定のC++変換へ戻す場合は、`UserSetting.ini`の`use_python_image_conversion`を`false`にするか、該当行を削除します。


### 【中級編】
・ワークフローは自分で修正しても大丈夫？

問題ありません。
以下のルールは守ってください。

- キャンバスの画像をINPUTにする場合は、ファイル名は「temp_img_req_yyyyMMddhhmmss.png」にする。
- SubImageの画像をINPUTにする場合は、Picture 2 を「temp_subimg_req_yyyyMMddhhmmss.png」、Picture 3 を「temp_subimg2_req_yyyyMMddhhmmss.png」、Picture 4 を「temp_subimg3_req_yyyyMMddhhmmss.png」にする。
- Promptの文章を渡す場合、###input1###にする。
- Negative Promptの文章を渡す場合、###input2###にする。
- 出力画像のプレフィックスは「CLIPSTUDIO_ComfyUI_PLUGIN\CCPImage」にする。生成されるファイル名が「CCPImage_xxxx.png」になるようにする。
- 他の画像をインプットとする場合、名前が「CCPImage」にならないようにする。
- 上記を満たしたjsonファイルを「エクスポート（API）」で保存し、ComfyUIPluginのフォルダに格納する。

・自分で作ったワークフローは使える？

利用できます。
ワークフローは前述のルールを守ってください。
ComfyUIPluginのフォルダの UserSetting.ini に以下のようにセクションを追加してください。
「エクスポート（API）」したファイルはComfyUIPluginのフォルダに格納してください。

    [Flux Kontext dev]
        template_workflow_filename = "エクスポート（API）したjsonのファイル名"
        prompt = "プロンプトの初期設定"
        negative_prompt = ""

・inpaint的な使い方できる？

v0.5.0から可能です。

### 【上級編】
・実装が気に入りません。ビルドしなおすには？

ごめんて。<br>
ビルドは「src/build.bat」を参照してください。両フィルターのcpmファイルが従来のComfyUIPluginフォルダへ出力されます。ビルド前にCLIP STUDIO PAINT EXを終了してください。

・画像変換にPythonは必要ですか？

既定では不要です。C++からWindows標準のWICを呼び出してPNG/BMPを変換します。問題の切り分けなどで必要な場合は、`UserSetting.ini`からPython（Pillow）変換にできます。

・macOS版を使うには？

ReleaseからMac版をダウンロードし、「install.sh」を実行してください。

## 補足情報

### ComfyUIPlugin.ini / UserSetting.ini の設定値について

- `ComfyUIPlugin.ini` は配布時の既定値が記載されています。アップデート時に上書きされるため、直接修正しないでください。
- `UserSetting.ini` に同じキーを記載すると、既定値を上書きできます。セクションの追加もこちらで行ってください。
- server_address ： ComfyUIのAPIのcurl実行で利用
- api_key ： NanoBananaなど有料のAPIを呼び出す場合に必要なログイン用
- getimage_retry_max_count ： 画像が生成されるまでポーリングする際のリトライ回数
- getimage_retry_wait_seconds ： 画像が生成されるまでポーリングする際のリトライ間隔（秒）

### テンプレートのマーカーについて

ComfyUIのAPI呼び出し時、テンプレート内の文字列を以下のように置き換えてPOSTします。

- temp_img_req_yyyyMMddhhmmss.png ： キャンバスの画像のファイル名
- temp_subimg_req_yyyyMMddhhmmss.png ： SubImageの画像のファイル名
- ###input1### ： プロンプト
- ###input2### ： ネガティブプロンプト

また、生成結果のhistoryの取得結果から、「CCPImage」という文字を探してファイルダウンロードするため、生成結果以外に「CCPImage」という文字を含めると生成結果をレイヤーに反映できません。
