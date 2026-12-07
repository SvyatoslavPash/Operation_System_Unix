package com.example.worker;

import com.example.common.HashTask;
import org.springframework.amqp.rabbit.annotation.RabbitListener;
import org.springframework.data.redis.core.StringRedisTemplate;
import org.springframework.stereotype.Component;

import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.HexFormat;

@Component
public class HashWorker {
    private final StringRedisTemplate redis;

    public HashWorker (StringRedisTemplate redis) {
        this.redis = redis;
    }

    @RabbitListener(queues = RabbitConfig.QUEUE)
    public void handle(HashTask task) throws Exception {
        String host = System.getenv().getOrDefault("HOSTNAME", "unknown");
        System.out.printf(" [x] Worker %s got task %s%n", host, task.taskId());

        Thread.sleep(2000);

        MessageDigest md = MessageDigest.getInstance("SHA-256");
        byte[] digest = md.digest(task.text().getBytes(StandardCharsets.UTF_8));
        String hash = HexFormat.of().formatHex(digest);

        redis.opsForValue().set(task.taskId(), hash);
        System.out.printf(" [x] Task %s complete.%n", task.taskId());
    }
}