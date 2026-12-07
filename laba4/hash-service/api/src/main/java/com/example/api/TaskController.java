package com.example.api;

import com.example.common.HashTask;
import org.springframework.amqp.rabbit.core.RabbitTemplate;
import org.springframework.data.redis.core.StringRedisTemplate;
import org.springframework.http.ResponseEntity;
import org.springframework.web.bind.annotation.*;

import java.util.Map;
import java.util.UUID;

@RestController
public class TaskController {
    private final RabbitTemplate rabbit;
    private final StringRedisTemplate redis;

    public TaskController(RabbitTemplate rabbit, StringRedisTemplate redis) {
        this.rabbit = rabbit;
        this.redis = redis;
    }

    private String host() {
        return System.getenv().getOrDefault("HOSTNAME", "unknown");
    }

    @PostMapping("/submit")
    public ResponseEntity<?> submit(@RequestBody Map<String, String> body) {
        String text = body.getOrDefault("text", "");
        String taskId = UUID.randomUUID().toString();

        rabbit.convertAndSend(RabbitConfig.QUEUE, new HashTask(taskId, text));

        return ResponseEntity.accepted().body(Map.of(
                "task_id", taskId,
                "status", "queued",
                "handled_by", host()
        ));
    }

    @GetMapping("/result/{taskId}")
    public ResponseEntity<?> result(@PathVariable String taskId) {
        String hash = redis.opsForValue().get(taskId);
        if (hash != null) {
            return ResponseEntity.ok(Map.of(
                    "task_id", taskId,
                    "hash", hash
            ));
        }

        return ResponseEntity.status(404).body(Map.of(
                "task_id", taskId,
                "status", "processing",
                "handled_by", host()
        ));
    }
}