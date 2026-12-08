// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

#include "texture_size_helper.h"

#include <QtGui/rhi/qrhi.h>
#include <QtQuick/QQuickWindow>

QnTextureSizeHelper::QnTextureSizeHelper(QQuickWindow *window, QObject *parent)
:
    QObject(parent),
    m_maxTextureSize(4096)
{
    if (window)
    {
        connect(window, &QQuickWindow::beforeSynchronizing, this,
            [this, window]()
            {
                disconnect(window, nullptr, this, nullptr);

                const auto rhi = window->rhi();
                if (!rhi)
                    return;

                NX_MUTEX_LOCKER lock(&m_mutex);
                m_maxTextureSize = rhi->resourceLimit(QRhi::TextureSizeMax);
            },
            Qt::DirectConnection);
    }
}

int QnTextureSizeHelper::maxTextureSize() const
{
    NX_MUTEX_LOCKER lock(&m_mutex);
    return m_maxTextureSize;
}
