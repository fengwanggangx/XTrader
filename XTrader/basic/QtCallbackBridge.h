#pragma once

#include "TMessagePump.h"
#include <QCoreApplication>
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <utility>

template <typename Owner, typename Fn>
bool PostToQt(QPointer<Owner> safeOwner, Fn&& fn)
{
	QCoreApplication* pApp = QCoreApplication::instance();
	if (nullptr == pApp)
	{
		return false;
	}
	return QMetaObject::invokeMethod(pApp, [safeOwner, fn = std::forward<Fn>(fn)]() mutable
	{
		if (!safeOwner.isNull())
		{
			fn(safeOwner.data());
		}
	}, Qt::QueuedConnection);
}

template <typename Event, typename Owner>
_TyCallbackId BindToQt(TMessagePump<Event>& dispatcher, Owner* owner, std::function<void(const Event&)> callback)
{
	QPointer<Owner> safeOwner(owner);
	return dispatcher.Subscribe([safeOwner, callback = std::move(callback)](const Event& event)
	{
		PostToQt(safeOwner, [callback, event](Owner*)
		{
			if (nullptr != callback)
			{
				callback(event);
			}
		});
	});
}
