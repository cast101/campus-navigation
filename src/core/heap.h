// heap.h —— 自行实现的二叉堆（优先队列）
// 用数组模拟一棵完全二叉树，实现优先队列
// 为什么不用 std::priority_queue：任务书要求核心数据结构自己实现，
// 且 Dijkstra、游览路线规划都要用到"每次取最小"的堆，自己写一份可以在
// 报告里完整讲清楚 sift-up / sift-down 的过程与 O(log n) 复杂度。
#pragma once

#include <cstddef>
#include <utility>
#include <vector>

// ============================================================================
// 自行实现的二叉堆（优先队列）
// 接口：push / pop / top / empty / size；Compare(a,b)==true 表示 a 优先级更高。
// 存储：0 基下标数组，parent(i)=(i-1)/2，children=2i+1、2i+2。最顶部的元素的下标为0
// 复杂度：push/pop 都是 O(log n)，top 为 O(1)；Dijkstra 用它把“取最小”降到 log 级。
// ============================================================================
namespace cn
{

// 数组存储的小顶堆：Compare(a, b) 为 true 表示 a 应排在 b 之前（a 更小）
template <class T, class Compare> class BinaryHeap
{
  public:
    BinaryHeap() = default;//默认构造
    explicit BinaryHeap(Compare cmp) : cmp_(std::move(cmp)) //传入比较器构造
    {
    }

    bool empty() const //判断是否为空
    {
        return data_.empty();
    }
    std::size_t size() const //元素个数
    {
        return data_.size();
    }
    const T &top() const //返回堆顶元素（最小者）引用，不弹出
    {
        return data_.front();
    }

    void push(const T &value) //入堆，插入后上浮维持堆序
    {
        data_.push_back(value);
        siftUp(data_.size() - 1);
    }

    // 弹出堆顶（最小值），返回被弹出的元素
    T pop()
    {
        T out = std::move(data_.front());
        data_.front() = std::move(data_.back());
        data_.pop_back();
        if (!data_.empty())
            siftDown(0);
        return out;
    }

  private:
    // 上浮：新元素不断与父节点比较，比父节点小就交换，直到满足堆序
    void siftUp(std::size_t i)
    {
        while (i > 0)
        {
            const std::size_t parent = (i - 1) / 2;
            if (!cmp_(data_[i], data_[parent])) //当前元素比父节点大，就break
                break;
            std::swap(data_[i], data_[parent]); //当前元素比父节点小，就交换该元素与父节点元素
            i = parent;
        }
    }

    // 下沉：堆顶被替换后，与两个孩子中较小的那个交换，直到叶子
    void siftDown(std::size_t i)
    {
        const std::size_t n = data_.size();
        while (true)
        {
            std::size_t best = i;
            const std::size_t left = 2 * i + 1;
            const std::size_t right = 2 * i + 2;
            if (left < n && cmp_(data_[left], data_[best]))
                best = left;
            if (right < n && cmp_(data_[right], data_[best]))
                best = right;
            if (best == i)
                break;
            std::swap(data_[i], data_[best]);
            i = best;
        }
    }

    std::vector<T> data_;
    Compare cmp_{};
};

} // namespace cn