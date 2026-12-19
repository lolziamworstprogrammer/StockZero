[app]
title = StockZero
package.name = stockzero
package.domain = com.stockzero
source.dir = .
source.include_exts = py,kv,png,jpg,atlas,txt,nnue
version = 0.1.0
requirements = python3,kivy,python-chess
orientation = portrait
fullscreen = 0

[buildozer]
log_level = 2
warn_on_root = 1

[android]
android.api = 35
android.minapi = 23
android.archs = arm64-v8a
android.accept_sdk_license = True
