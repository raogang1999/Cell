import random
import time


def quicksort(arr):
    if len(arr) <= 1:
        return arr
    pivot = arr[len(arr) // 2]
    left = [x for x in arr if x < pivot]
    mid = [x for x in arr if x == pivot]
    right = [x for x in arr if x > pivot]
    return quicksort(left) + mid + quicksort(right)


if __name__ == "__main__":
    random.seed(42)
    data = [random.randint(1, 10000) for _ in range(20)]
    print(f"Input:  {data}")

    t0 = time.time()
    result = quicksort(data)
    elapsed = (time.time() - t0) * 1000

    print(f"Output: {result}")
    print(f"Sorted: {result == sorted(data)}")
    print(f"Time:   {elapsed:.3f} ms")
    print(f"Size:   {len(data)} elements")
