// Copyright 2018-present Network Optix, Inc. Licensed under MPL 2.0: www.mozilla.org/MPL/2.0/

import QtQuick
import QtQuick.Controls
import QtQuick.Shapes

import Nx.Core
import Nx.Core.Controls
import Nx.Items

import nx.vms.client.mobile
import nx.vms.client.mobile.timeline as Timeline

Item
{
    id: view

    property alias chunkProvider: loader.chunkProvider
    property alias objectsType: loader.objectsType
    property alias bookmarksTextFilter: loader.bookmarksTextFilter
    property alias bottomBoundMs: loader.bottomBoundMs
    property alias topBoundMs: loader.topBoundMs

    property alias startTimeMs: loader.startTimeMs
    property alias durationMs: loader.durationMs
    property alias liveTimeMs: loader.liveTimeMs
    readonly property real millisecondsPerPixel: durationMs / Math.max(height, 1)
    readonly property alias bucketSizeMs: loader.bucketSizeMs

    property real currentPositionMs: -1

    property alias minimumStackDurationMs: loader.minimumStackDurationMs

    property real tileHeight: 100
    property real spacing: 4

    property int fadeDurationMs: 100

    enum Direction { Upward, Downward }
    property int direction: ObjectsList.Upward

    property bool interactive: true

    // Whether the list loads the objects without displaying them: no delegates are created, while
    // the data derived from the objects (`bookmarkChunks`, `hasContent`, `topBoundMs`) and the
    // preloader delegates stay available.
    property bool headless: false

    property alias maxObjectsPerBucket: loader.maxObjectsPerBucket

    readonly property alias bookmarkChunks: loader.bookmarkChunks
    readonly property alias hasContent: loader.hasContent

    property Component delegate: Component { ObjectsListDelegate {} }
    property Component preloaderDelegate

    readonly property SkeletonController skeletonController: SkeletonController
    {
        skeletonWidth: view.width
    }

    signal tapped(Timeline.MultiObjectData modelData, Item tile)
    signal singleTapped(Timeline.MultiObjectData modelData, Item tile)
    signal doubleTapped(Timeline.MultiObjectData modelData, Item tile)
    signal longPressed(Timeline.MultiObjectData modelData, Item tile)

    function timeToPosition(timeMs)
    {
        const pos = (timeMs - startTimeMs) / millisecondsPerPixel
        return direction === ObjectsList.Upward ? (height - pos) : pos
    }

    function invalidateData(timestampMs)
    {
        loader.invalidateData(timestampMs)
    }

    /**
     * A bracket of functions to temporarily freeze/unfreeze object list updates.
     * Useful if a complex repositioning is required and it might not require the full reset.
     * Adjust `startTimeMs`, `durationMs` and `height` between these two calls, and if the final
     * `bucketSizeMs` doesn't change, no full reset happens.
     */
    function beginBatchUpdate() { loader.beginBatchUpdate() }
    function endBatchUpdate() { loader.endBatchUpdate() }

    clip: true

    Timeline.ObjectsLoader
    {
        id: loader

        bucketSizeMs: Math.round(view.millisecondsPerPixel * (view.tileHeight + view.spacing))

        onBucketsReset:
        {
            for (let index = 0; index < d.holders.length; ++index)
                d.releaseItem(index, /*animated*/ true)

            d.holders.length = loader.count()

            for (let index = 0; index < d.holders.length; ++index)
                d.ensureItem(index, loader.bucket(index))
        }

        onScrolledIn: (first, count) =>
        {
            const end = first + count
            for (let index = first; index < end; ++index)
            {
                d.holders.splice(index, 0, undefined)
                d.ensureItem(index, loader.bucket(index))
            }
        }

        onScrolledOut: (first, count) =>
        {
            for (let i = 0; i < count; ++i)
                d.releaseItem(first + i, /*animated*/ false)

            d.holders.splice(first, count)
        }

        onBucketChanged: (index) =>
        {
            d.holders[index].bucket = loader.bucket(index)
        }
    }

    Component
    {
        id: delegateHolderComponent

        Item
        {
            id: delegateHolder

            property var bucket
            property bool pooled: false
            property bool fadingOut: false
            readonly property alias item: delegateLoader.item
            readonly property bool active: !pooled && !fadingOut && !d.forcedSkeletons
            readonly property bool forcedSkeleton: !pooled && !fadingOut && d.forcedSkeletons

            readonly property bool isPreloaderNeeded: active
                && loader.hasContent !== false
                && !loader.synchronous
                && bucket?.state === Timeline.ObjectBucket.Initial
                && bucket.isLoading

            signal fadeOutFinished()

            y:
            {
                const pos = view.timeToPosition(bucket?.startTimeMs ?? 0)
                return view.direction === ObjectsList.Upward ? (pos - height) : pos
            }

            width: view.width
            height: view.tileHeight + view.spacing
            visible: !pooled && !!bucket

            Loader
            {
                id: delegateLoader

                readonly property var modelData: delegateHolder.bucket?.data
                readonly property ObjectsList objectsList: view

                sourceComponent: view.delegate
                active: !view.headless

                y: view.spacing / 2
                width: delegateHolder.width
                height: view.tileHeight

                // Default state is just created or pooled.
                opacity: 0.0

                visible: opacity > 0.0
                layer.enabled: opacity < 1.0

                states: [
                    State
                    {
                        name: "Initial"

                        when: delegateHolder.active
                            && delegateHolder.bucket?.state === Timeline.ObjectBucket.Initial
                            && !delegateHolder.bucket?.isLoading
                    },

                    State
                    {
                        name: "Empty"

                        when: delegateHolder.active
                            && delegateHolder.bucket?.state === Timeline.ObjectBucket.Empty
                    },

                    State
                    {
                        name: "VisibleStatesBase"
                        PropertyChanges { target: delegateLoader; opacity: 1.0 }
                    },

                    State
                    {
                        name: "LoadingSkeleton"
                        extend: "VisibleStatesBase"

                        when: delegateHolder.active
                            && d.skeletonsEnabled
                            && delegateHolder.bucket?.state === Timeline.ObjectBucket.Initial
                            && delegateHolder.bucket?.isLoading
                    },

                    State
                    {
                        name: "Ready"
                        extend: "VisibleStatesBase"

                        when: delegateHolder.active
                            && delegateHolder.bucket?.state === Timeline.ObjectBucket.Ready
                    },

                    State
                    {
                        name: "ForcedSkeleton"
                        extend: "VisibleStatesBase"
                        when: delegateHolder.forcedSkeleton
                    },

                    State
                    {
                        name: "FadingOut"
                        when: delegateHolder.fadingOut
                    }
                ]

                transitions: [
                    Transition
                    {
                        from: "Initial,Empty"
                        to: "Ready,LoadingSkeleton,ForcedSkeleton"
                        reversible: true
                        NumberAnimation { property: "opacity"; duration: view.fadeDurationMs }
                    },

                    Transition
                    {
                        from: "Ready,LoadingSkeleton,ForcedSkeleton"
                        to: "FadingOut"

                        SequentialAnimation
                        {
                            NumberAnimation { property: "opacity"; duration: view.fadeDurationMs }
                            ScriptAction { script: delegateHolder.fadeOutFinished() }
                        }
                    },

                    Transition
                    {
                        from: "*"
                        to: "FadingOut"
                        ScriptAction { script: Qt.callLater(() => delegateHolder.fadeOutFinished()) }
                    }
                ]

                InteractiveItem.name: delegateHolder.bucket?.state === Timeline.ObjectBucket.Ready
                    && !delegateHolder.fadingOut && modelData?.count === 1
                        ? "timelineObject"
                        : ""

                InteractiveItem.interactionSource: tapHandler
            }

            Loader
            {
                readonly property var startTimeMs: delegateHolder.bucket?.startTimeMs ?? 0
                readonly property real durationMs: view.bucketSizeMs

                sourceComponent: view.preloaderDelegate
                anchors.fill: delegateHolder

                opacity: delegateHolder.isPreloaderNeeded ? 1.0 : 0.0
                visible: opacity > 0.0
            }

            TapHandler
            {
                id: tapHandler

                enabled: view.interactive
                    && !view.headless
                    && delegateHolder.bucket?.state === Timeline.ObjectBucket.Ready

                // Ensure the handler takes exclusive grab on press.
                gesturePolicy: TapHandler.WithinBounds

                exclusiveSignals: TapHandler.SingleTap | TapHandler.DoubleTap

                onTapped:
                    view.tapped(delegateHolder.bucket.data, delegateHolder.item)

                onLongPressed:
                    view.longPressed(delegateHolder.bucket.data, delegateHolder.item)

                onSingleTapped:
                {
                    if (enabled) //< This signal is delayed, prevent it when it's not desired.
                        view.singleTapped(delegateHolder.bucket.data, delegateHolder.item)
                }

                onDoubleTapped:
                {
                    if (enabled) //< This signal is delayed, prevent it when it's not desired.
                        view.doubleTapped(delegateHolder.bucket.data, delegateHolder.item)
                }
            }
        }
    }

    NxObject
    {
        id: d

        property var holders: []
        property var pooledHolders: []

        // Don't show skeletons when the last content existence query returned false
        // (so we may have a placeholder up).
        readonly property bool skeletonsEnabled: view.hasContent !== false

        readonly property bool forcedSkeletons:
        {
            if (!d.skeletonsEnabled || !view.chunkProvider)
                return false

            switch (view.objectsType)
            {
                case Timeline.ObjectsLoader.ObjectsType.motion:
                    return view.chunkProvider.loadingMotion

                case Timeline.ObjectsLoader.ObjectsType.analytics:
                    return view.chunkProvider.loadingAnalytics

                case Timeline.ObjectsLoader.ObjectsType.bookmarks:
                    return false
            }
        }

        function ensureItem(index, bucket)
        {
            let holder = holders[index]
            if (holder)
            {
                holder.bucket = bucket
                return
            }

            holder = pooledHolders.pop()
            if (holder)
            {
                holder.bucket = bucket
                holder.fadingOut = false //< Just to be safe.
                holder.pooled = false
            }
            else
            {
                holder = delegateHolderComponent.createObject(view, {bucket: bucket})
                holder.fadeOutFinished.connect(() => poolHolder(holder))
            }

            holders[index] = holder
        }

        function releaseItem(index, animated)
        {
            const holder = holders[index]
            if (!holder)
                return

            holders[index] = undefined
            if (animated)
                holder.fadingOut = true
            else
                poolHolder(holder)
        }

        function poolHolder(holder)
        {
            if (!holder)
                return

            holder.bucket = undefined
            holder.fadingOut = false
            holder.pooled = true
            pooledHolders.push(holder)
        }
    }
}
