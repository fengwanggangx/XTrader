# Strategy management regression tests

Run from an MSVC developer shell with CMake and Qt 6 available:

```powershell
cmake -S XTrader/tests/strategy -B .build/strategy-management-tests -DCMAKE_PREFIX_PATH=D:/Qt/6.11.2/msvc2022_64
cmake --build .build/strategy-management-tests --config Debug
$env:PATH = "D:/Qt/6.11.2/msvc2022_64/bin;D:/codex/CS/XTrader/XTrader/libs/debug;$env:PATH"
ctest --test-dir .build/strategy-management-tests -C Debug --output-on-failure
```

Adjust the Qt and repository paths for the local installation. The test replaces
session transport and account storage with local fakes; it sends no network
requests. Production strategy service, editor, and strategy management view are
compiled directly. Coverage includes invalid subscriptions and parameters,
runtime edit guards, stale in-flight replies, disconnect and timeout recovery,
account identity preservation, modal deletion refresh, and queued UI invalidation.

## Four-strategy implementation checks

Build the dedicated targets to validate the four strategy forms and compile the production strategy view:

```powershell
cmake --build .build/strategy-management-tests --config Debug --target FourStrategyUiTests strategy_view_compile
ctest --test-dir .build/strategy-management-tests -C Debug -R FourStrategyUiTests --output-on-failure
```

These checks cover typed parameters, thresholds, generated subscriptions, immutable account/type/security binding, configuration revision and action response routing. They use production dialog/service code with local transport and account fixtures. The older `StrategyManagementTests` target is separate and has not been validated for the new forms.

Cross-service protocol checks are in `../test_strategy_protocol.py`; run with Python protobuf installed and `PROTOC` pointing to protoc 29.3. They compare shared strategy messages across four projects, local request enums and the shared client/engine parameter validator.

### AI interaction regression

FourStrategyUiTests also builds the production AI view and service. It exercises screen references, back navigation, cancellation, late replies, conversation reset and the actual 15-second timeout. Allow at least 17 seconds for the timeout scenario. All four draft types are loaded into the editor with auto-start and enablement disabled. No live account or model is required.

## 策略实例详情验收

使用已有 Debug 测试工程运行 `ctest -R "^(StrategyManagementTests|StrategyFormsOnly)$" --output-on-failure`。StrategyFormsOnly 使用 `FourStrategyUiTests --strategy-only`，只跳过独立的 AI 聊天窗口检查，完整 FourStrategyUiTests 保持原有断言。

- 设置 `STRATEGY_PREVIEW` 为已存在的目录后，StrategyManagementTests 在该目录输出三个页签截图。设置 `STRATEGY_DARK=1` 可以使用深色测试调色板。
- XEngine 的 StrategyDashboardTests 成功时会把合成成交对应的 JSON 输出到标准输出。保存为 UTF-8 文件后，将 `STRATEGY_FIXTURE` 指向该文件运行 StrategyManagementTests，可验证服务端输出与客户端展示一致。测试不需要接入交易账户。
- 测试预期为同账户、同证券、两个策略及手工交易。策略 42 买入 200 股（10 元），卖出 100 股（11 元），每笔费用 1 元，最新价 12 元。剩余成本 1000.50 元，实现盈亏 98.50 元，浮动盈亏 199.50 元，累计盈亏 298 元。今日收益率分母为昨收市值加今日买入含费成本 2001 元，结果 14.89%。
