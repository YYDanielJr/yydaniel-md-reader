# 公式与图表

勾股定理 $a^2+b^2=c^2$ 与欧拉恒等式 \(e^{i\pi}+1=0\) 都可以写在行内。

## 数学公式

$$
\int_{-\infty}^{+\infty} e^{-x^2}\,dx = \sqrt{\pi}
\qquad
\sum_{k=1}^{n} k = \frac{n(n+1)}{2}
$$

\[
\begin{bmatrix}
\cos\theta & -\sin\theta\\
\sin\theta & \cos\theta
\end{bmatrix}
\begin{pmatrix}x\\y\end{pmatrix}
=
\begin{pmatrix}x'\\y'\end{pmatrix}
\]

## 流程图

```mermaid
flowchart LR
    A[打开文档] --> B{有改动？}
    B -->|有| C[保存]
    B -->|无| D[关闭]
    C --> D
```

## 时序图

```mermaid
sequenceDiagram
    participant E as 编辑器
    participant P as 预览
    E->>P: 更新文档
    P-->>E: 排版完成
```

## 饼图

```mermaid
pie title 阅读时长
    "技术" : 45
    "历史" : 35
    "文学" : 20
```

## 公式代码块

```math
f(x) = \begin{cases}
x^2, & x \ge 0 \\
-x, & x < 0
\end{cases}
```
