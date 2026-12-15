# 交易账户连接与验证

先登录 XEngine。新增账户时从服务端柜台目录选择券商、站点，填写账户，保留前导零。新增成功后，在账户行点击连接，在遮挡输入框中输入本次交易密码。取消或留空不会发送请求。

## 请求与存储

- `TRADE_ACCOUNT_ADD (65)` 发送 `broker_id`、`broker_name`、`site` 和 `account`。XEngine 在兼容旧表结构的同时将该绑定的 password 写为空串，重新保存会撤销原验证。
- `TRADE_ACCOUNT_LOGIN (8)` 通过 extra 发送 `broker_id`、`account` 和 `password`。密码按原文传递，限 1 至 128 字节。XEngine 从当前用户的绑定取得站点，交给 XBroker 验证。成功后才允许访问该账户的交易和策略数据。
- `TRADE_ACCOUNT_LIST_QUERY (9)` 按当前用户查询绑定，返回 `account_list`，其中不包含密码。请求与响应按 id 关联。

## 升级与安全

XTrader 与 XEngine 需配套升级。旧客户端连接时不带密码会被拒绝。服务重启、柜台断连或重存绑定后需重新验证。旧记录不会在启动时批量清除，需另行安排历史凭据清理与轮换。

以上变更针对交易密码。桌面端记住 XEngine 用户登录密码是独立功能。交易验证仍需传递密码，只在受保护链路上使用。当前验收范围仅为隔离模拟柜台。
