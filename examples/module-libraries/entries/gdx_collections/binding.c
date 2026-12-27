#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_Array = zx_import("ziran/gdx/collections", "Array");
  zx_set(api, "Array", v_Array);
  zxv_export("Array", v_Array);
  Value v_ArrayIterable = zx_import("ziran/gdx/collections", "ArrayIterable");
  zx_set(api, "ArrayIterable", v_ArrayIterable);
  zxv_export("ArrayIterable", v_ArrayIterable);
  Value v_ArrayIterator = zx_import("ziran/gdx/collections", "ArrayIterator");
  zx_set(api, "ArrayIterator", v_ArrayIterator);
  zxv_export("ArrayIterator", v_ArrayIterator);
  Value v_ArrayMap = zx_import("ziran/gdx/collections", "ArrayMap");
  zx_set(api, "ArrayMap", v_ArrayMap);
  zxv_export("ArrayMap", v_ArrayMap);
  Value v_DelayedRemovalArray =
      zx_import("ziran/gdx/collections", "DelayedRemovalArray");
  zx_set(api, "DelayedRemovalArray", v_DelayedRemovalArray);
  zxv_export("DelayedRemovalArray", v_DelayedRemovalArray);
  Value v_IntSet = zx_import("ziran/gdx/collections", "IntSet");
  zx_set(api, "IntSet", v_IntSet);
  zxv_export("IntSet", v_IntSet);
  Value v_LongMap = zx_import("ziran/gdx/collections", "LongMap");
  zx_set(api, "LongMap", v_LongMap);
  zxv_export("LongMap", v_LongMap);
  Value v_LongQueue = zx_import("ziran/gdx/collections", "LongQueue");
  zx_set(api, "LongQueue", v_LongQueue);
  zxv_export("LongQueue", v_LongQueue);
  Value v_LongSet = zx_import("ziran/gdx/collections", "LongSet");
  zx_set(api, "LongSet", v_LongSet);
  zxv_export("LongSet", v_LongSet);
  Value v_ObjectIntMap = zx_import("ziran/gdx/collections", "ObjectIntMap");
  zx_set(api, "ObjectIntMap", v_ObjectIntMap);
  zxv_export("ObjectIntMap", v_ObjectIntMap);
  Value v_ObjectLongMap = zx_import("ziran/gdx/collections", "ObjectLongMap");
  zx_set(api, "ObjectLongMap", v_ObjectLongMap);
  zxv_export("ObjectLongMap", v_ObjectLongMap);
  Value v_ObjectSet = zx_import("ziran/gdx/collections", "ObjectSet");
  zx_set(api, "ObjectSet", v_ObjectSet);
  zxv_export("ObjectSet", v_ObjectSet);
  Value v_OrderedMap = zx_import("ziran/gdx/collections", "OrderedMap");
  zx_set(api, "OrderedMap", v_OrderedMap);
  zxv_export("OrderedMap", v_OrderedMap);
  Value v_OrderedSet = zx_import("ziran/gdx/collections", "OrderedSet");
  zx_set(api, "OrderedSet", v_OrderedSet);
  zxv_export("OrderedSet", v_OrderedSet);
  Value v_PooledLinkedList = zx_import("ziran/gdx/collections", "PooledLinkedList");
  zx_set(api, "PooledLinkedList", v_PooledLinkedList);
  zxv_export("PooledLinkedList", v_PooledLinkedList);
  Value v_SnapshotArray = zx_import("ziran/gdx/collections", "SnapshotArray");
  zx_set(api, "SnapshotArray", v_SnapshotArray);
  zxv_export("SnapshotArray", v_SnapshotArray);
  Value v_Sort = zx_import("ziran/gdx/collections", "Sort");
  zx_set(api, "Sort", v_Sort);
  zxv_export("Sort", v_Sort);
  Value v_SortedIntList = zx_import("ziran/gdx/collections", "SortedIntList");
  zx_set(api, "SortedIntList", v_SortedIntList);
  zxv_export("SortedIntList", v_SortedIntList);
  zxv_export("Library", api);
}
