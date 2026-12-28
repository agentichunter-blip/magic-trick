// mm_burst_read_to_stream.v
//
// Generates an output stream aligned with the input timings
// by performing memory mapped burst reads

module mm_burst_read_to_stream #(
    parameter base_pointer = 23'h0
)
(
    input               hClk,
    input               hVsync,
    input               hHsync,
    input               hValid,
    input               xClk,    
        
    input               xRamReady,
    input               xStreamValid,
    input       [15:0]  xStreamData,
    input               xWrBurstDone,
    output  reg         xGbReqRead,
    
    output  reg [15:0]  hWrBurstQ,
    output  reg [22:0]  xGbAddress
    
);

    localparam LINE_DEPTH = 160;

    reg [15:0] lineRam [LINE_DEPTH-1:0];//23039:0];
    initial begin : init_RAM
      integer i;
      for (i = 0; i < LINE_DEPTH; i = i + 1) lineRam[i] = 16'b0;
    end
    
    reg [14:0] xLineRam_wa;
    reg [14:0] hLineRam_ra;

    reg hVsync_r1;
    always@(posedge hClk)
        hVsync_r1 <= hVsync;

    reg hHsync_r1;
    always@(posedge hClk)
        hHsync_r1 <= hHsync;
        
    wire hStartOfFrame = ~hVsync_r1 & hVsync;
    always@(posedge hClk)
        hHsync_r1 <= hHsync;
    wire hStartOfLine = ~hHsync_r1 & hHsync;

    always@(posedge hClk)
        if(hStartOfFrame)
            hLineRam_ra <= 'd0;
        else
            if(hValid)
            begin
                if (hLineRam_ra < LINE_DEPTH) 
                    hLineRam_ra <= hLineRam_ra + 1'd1;
            end
            else
                if(hStartOfLine)
                    hLineRam_ra <= 'd0;
        
    always@(posedge hClk)
        hWrBurstQ <= lineRam[hLineRam_ra];

    always@(posedge xClk)
        if(xStreamValid)
            lineRam[xLineRam_wa] <= xStreamData;
    
    always@(posedge xClk)
    begin
        if(xStreamValid)
            xLineRam_wa <= xLineRam_wa + 1'd1;
         
        if(xWrBurstDone)
            xLineRam_wa <= 'd0;
    end

    // TODO - cleanup CDC
            
    reg [3:0] xHsync_sr;
    always@(posedge xClk)
        xHsync_sr <= {xHsync_sr[2:0], hHsync};
    wire xEndOfLine = xHsync_sr[3:2] == 2'b10;

    reg [3:0] xVsync_sr;
    always@(posedge xClk)
        xVsync_sr <= {xVsync_sr[2:0], hVsync};
    wire xStartOfFrame = xVsync_sr[3:2] == 2'b01;

    // Line k+1 is fetched at the end of line k. ChroMagic fetches line 0 only at
    // the start of the frame. That is in time for the running Game Boy (first
    // pixel 356 hClk later), but with the LCD off or no cartridge the stand-in
    // picture (videoBypass) starts 12 hClk later, so the start of row 0 showed
    // whatever was fetched last: memory past the end of the picture (corrupted
    // pixels at the top left, issue #16). Prefetch line 0 at the end of the last
    // line instead, and at the start of the frame only if that did not happen.
    localparam LAST_LINE = 143;
    reg [7:0] xLineCount = 8'd0;
    reg xPrefetched = 1'b0;
    always@(posedge xClk)
    begin
        xGbReqRead <= 1'd0;
        if(xStartOfFrame)
        begin
            xLineCount <= 8'd0;
            xPrefetched <= 1'b0;
            xGbAddress <= base_pointer;
            if(!xPrefetched)
                xGbReqRead <= xRamReady;
        end
        else if(xEndOfLine)
        begin
            xGbReqRead <= xRamReady;
            if(xLineCount == LAST_LINE)
            begin
                xGbAddress <= base_pointer;
                xPrefetched <= 1'b1;
            end
            else
                xGbAddress <= xGbAddress + 2*LINE_DEPTH;
            if(xLineCount != 8'hff)
                xLineCount <= xLineCount + 1'd1;
        end
    end

endmodule
