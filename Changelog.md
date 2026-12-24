## 0.0.4
*INCOMPLETE*

## 0.0.3
+ Improved handling of clients with a `COR_STREAM_OBJECTIVE_TYPE_RATE` objective.
+ Fixed `cor_discardable_alloc` blocking multiple threads for milliseconds when arena is nearly full.

## 0.0.2
+ Clients with a `COR_STREAM_OBJECTIVE_TYPE_RATE` objective now meet it even when no other client sharing the device has one.
+ Clients without a rate objective, including unlabeled clients, now share the device time left over after rate objectives are met.

## 0.0.1
+ First pre-release.
