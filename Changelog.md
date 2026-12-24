## 0.0.3
+ Clients with a `COR_STREAM_OBJECTIVE_TYPE_RATE` objective now get the device time they need sooner when a burst of work arrives. Device shares are updated every 100 ms instead of every second, and follow the number of sessions in progress.
+ Fixed `cor_discardable_alloc` taking milliseconds, and blocking other threads using the same allocator, when it had to discard allocations from a nearly full allocator.

## 0.0.2
+ Clients with a `COR_STREAM_OBJECTIVE_TYPE_RATE` objective now meet it even when no other client sharing the device has one.
+ Clients without a rate objective, including unlabeled clients, now share the device time left over after rate objectives are met.

## 0.0.1
+ First pre-release.
