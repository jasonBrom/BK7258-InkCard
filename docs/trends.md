# 刚开机，趋势图怎么看

在空气主页短按中键。上下拨换指标，短按刷新显示，长按返回。主页数字和趋势图更新的时间不同。现在的读数放在右上角，曲线每五分钟记一个点，按刷新不会凭空多出一个点。

<p>
<img src="assets/print/423/trend_one.png" width="240" alt="第一次采样，只显示一个点和采样时间">
<img src="assets/print/423/trend_three.png" width="240" alt="三次采样，十分钟铺开画在整张图上">
<img src="assets/print/423/trend_sparse.png" width="240" alt="五条有效读数，两个时间段中间断开">
</p>

- 只有一条有效记录时，看中间的数值和时间。有第二条后，第一条在左，最后一条在右。上图中间那组从 21.2 °C 升到了 21.4 °C，用时十分钟。
- 两个点相距越久，横向距离越大。遇到无效数据，或相邻时间差达到七分半，连线就断开。看最右侧的时间，可以知道最后一条有效记录距现在有多久。
- 每个指标单独取范围，最多看最近 24 小时的 288 条记录。温度只动一点时，纵轴保留余量，下面的最低和最高仍是实际读数。这个短期窗口在内存里，重启后重新积累，TF 上的日志另存。
- 海拔计的短期曲线按读数先后铺开。它给走动时看相对起伏用，横轴和空气页的五分钟间隔不同。

[看改动前后的三个点](https://jasonbrom.github.io/BK7258-InkCard/compare.html#trend) · [缺测](https://jasonbrom.github.io/BK7258-InkCard/compare.html#gap) · [一天](https://jasonbrom.github.io/BK7258-InkCard/compare.html#day) · [海拔](https://jasonbrom.github.io/BK7258-InkCard/compare.html#height) · [坐标计算](../firmware/project/ap/trend_plot.h)
